#include "state/QualityCache.hpp"
#include "state/SettingsKeys.hpp"

#include <QDateTime>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSettings>

#include <algorithm>
#include <cmath>

namespace mikai::app {

const qint64 kQualityCacheTtlMs = 1800000;
const qint64 kNoSourceCacheTtlMs = 120000;
const int kQualityCacheMaxEntries = 240;

namespace {

QString defaultKey() { return QString::fromUtf8(kQualityUrls); }

bool fresh(qint64 fetchedAt, qint64 now) {
    // Tolerate subsecond wall-clock adjustments, but discard timestamps that
    // could otherwise keep an old signed URL alive after a clock correction.
    constexpr qint64 clockSkewMs = 1'000;
    return fetchedAt <= now + clockSkewMs && fetchedAt >= now - kQualityCacheTtlMs;
}

}  // namespace

QualityCache::QualityCache(QObject* parent) : QualityCache(defaultKey(), parent) {}

QualityCache::QualityCache(const QString& settingsKey, QObject* parent)
    : QObject(parent), key_(settingsKey) {}

QualityCache::~QualityCache() = default;

void QualityCache::setSettingsKey(const QString& key) {
    const QMutexLocker lock(&mutex_);
    key_ = key;
}

void QualityCache::prune() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (!fresh(it->fetchedAt, now) || it->qualities.isEmpty()) {
            dirty_ = true;
            it = entries_.erase(it);
        } else {
            ++it;
        }
    }
}

void QualityCache::load() {
    const QMutexLocker lock(&mutex_);
    if (dirty_) {
        qWarning() << "mikai: skipping quality cache load with unsaved changes for"
                   << QSettings().fileName();
        return;
    }
    entries_.clear();
    dirty_ = false;
    QSettings settings;
    const QString raw = settings.value(key_).toString();
    if (raw.isEmpty()) {
        return;
    }
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(raw.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        qWarning().noquote() << "mikai: could not read quality cache" << settings.fileName()
                             << QStringLiteral(":")
                             << (error.error != QJsonParseError::NoError
                                     ? error.errorString()
                                     : QStringLiteral("expected an object"));
        return;
    }
    const QJsonObject entries = document.object().value(QStringLiteral("entries")).toObject();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool needsWrite = false;
    for (auto it = entries.constBegin(); it != entries.constEnd(); ++it) {
        const QJsonObject record = it.value().toObject();
        // fetchedAt is persisted as qint64 milliseconds. One-release compat:
        // a value below 1e12 is the old double-seconds form, so multiply by
        // 1000; millisecond stamps are ~1.8e12 and cannot be confused with it.
        const double atValue = record.value(QStringLiteral("at")).toDouble(-1.0);
        if (!std::isfinite(atValue) || atValue <= 0.0 || atValue >= 9e18) {
            needsWrite = true;
            continue;
        }
        const qint64 fetchedAt = atValue < 1e12
                                     ? static_cast<qint64>(atValue * 1000.0)
                                     : static_cast<qint64>(atValue);
        if (!fresh(fetchedAt, now)) {
            needsWrite = true;
            continue;
        }
        const QJsonObject heights = record.value(QStringLiteral("heights")).toObject();
        QMap<int, QString> map;
        for (auto h = heights.constBegin(); h != heights.constEnd(); ++h) {
            bool ok = false;
            const int height = h.key().toInt(&ok);
            const QString url = h.value().toString();
            if (ok && height > 0 && !url.isEmpty()) {
                map.insert(height, url);
            } else {
                needsWrite = true;
            }
        }
        if (!map.isEmpty()) {
            entries_.insert(it.key(), Entry{fetchedAt, map});
            needsWrite = trimToLimit() || needsWrite;
        } else {
            needsWrite = true;
        }
    }
    dirty_ = needsWrite;
}

bool QualityCache::trimToLimit() {
    // One sort by fetchedAt, then drop the oldest entries in a single pass.
    const qsizetype excess = static_cast<qsizetype>(entries_.size()) - kQualityCacheMaxEntries;
    if (excess <= 0) {
        return false;
    }
    auto keys = entries_.keys();
    std::sort(keys.begin(), keys.end(), [this](const QString& a, const QString& b) {
        return entries_.value(a).fetchedAt < entries_.value(b).fetchedAt;
    });
    for (qsizetype i = 0; i < excess; ++i) {
        entries_.remove(keys.at(i));
    }
    return true;
}

void QualityCache::flushNow() {
    const QMutexLocker lock(&mutex_);
    prune();
    if (!dirty_) {
        // Avoid rewriting unchanged settings during teardown.
        return;
    }
    QJsonObject entries;
    for (auto it = entries_.constBegin(); it != entries_.constEnd(); ++it) {
        QJsonObject heights;
        for (auto h = it->qualities.constBegin(); h != it->qualities.constEnd(); ++h) {
            heights.insert(QString::number(h.key()), h.value());
        }
        QJsonObject record;
        record.insert(QStringLiteral("at"), QJsonValue(it->fetchedAt));
        record.insert(QStringLiteral("heights"), heights);
        entries.insert(it.key(), record);
    }
    QJsonObject root;
    root.insert(QStringLiteral("entries"), entries);
    QSettings settings;
    settings.setValue(key_, QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact)));
    settings.sync();
    dirty_ = settings.status() != QSettings::NoError;
}

void QualityCache::clear() {
    const QMutexLocker lock(&mutex_);
    entries_.clear();
    noSource_.clear();
    QSettings settings;
    settings.remove(key_);
    settings.sync();
    dirty_ = settings.status() != QSettings::NoError;
}

QMap<int, QString> QualityCache::qualities(const QString& embed) const {
    const QMutexLocker lock(&mutex_);
    const auto it = entries_.constFind(embed);
    if (it == entries_.constEnd()) {
        return {};
    }
    if (!fresh(it->fetchedAt, QDateTime::currentMSecsSinceEpoch())) {
        return {};
    }
    return it->qualities;
}

void QualityCache::remember(const QString& embed, const QMap<int, QString>& map,
                            qint64 nowMsecsSinceEpoch) {
    if (embed.isEmpty() || map.isEmpty()) {
        return;
    }
    const QMutexLocker lock(&mutex_);
    const qint64 stamp =
        nowMsecsSinceEpoch != 0 ? nowMsecsSinceEpoch : QDateTime::currentMSecsSinceEpoch();
    noSource_.remove(embed);
    entries_.insert(embed, Entry{stamp, map});
    dirty_ = true;
    trimToLimit();
}

void QualityCache::forget(const QString& embed) {
    const QMutexLocker lock(&mutex_);
    entries_.remove(embed);
    // The no-source mark goes too: the provider may well serve the episode now,
    // and a page-lifetime veto is not the place to keep a recovered one.
    noSource_.remove(embed);
    dirty_ = true;
}

bool QualityCache::isNoSource(const QString& embed, qint64 nowMsecsSinceEpoch) const {
    const QMutexLocker lock(&mutex_);
    const auto it = noSource_.constFind(embed);
    if (it == noSource_.constEnd()) return false;
    const qint64 now = nowMsecsSinceEpoch != 0 ? nowMsecsSinceEpoch : QDateTime::currentMSecsSinceEpoch();
    return now >= it.value() && now - it.value() < kNoSourceCacheTtlMs;
}

void QualityCache::markNoSource(const QString& embed, qint64 nowMsecsSinceEpoch) {
    if (embed.isEmpty()) return;
    const QMutexLocker lock(&mutex_);
    const qint64 now = nowMsecsSinceEpoch != 0 ? nowMsecsSinceEpoch : QDateTime::currentMSecsSinceEpoch();
    for (auto it = noSource_.begin(); it != noSource_.end();) {
        if (now < it.value() || now - it.value() >= kNoSourceCacheTtlMs) it = noSource_.erase(it);
        else ++it;
    }
    noSource_.insert(embed, now);
    while (noSource_.size() > kQualityCacheMaxEntries) {
        const auto oldest = std::min_element(noSource_.cbegin(), noSource_.cend());
        noSource_.remove(oldest.key());
    }
}

int QualityCache::size() const {
    const QMutexLocker lock(&mutex_);
    return static_cast<int>(entries_.size());
}

}  // namespace mikai::app

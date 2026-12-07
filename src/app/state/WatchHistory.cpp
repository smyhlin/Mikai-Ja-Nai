#include "state/WatchHistory.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLockFile>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <cmath>
#include <functional>
#include <mutex>
#include <utility>
#include <vector>

namespace mikai::app {
namespace {

QString defaultKey() { return QString::fromUtf8(kWatchHistoryKey); }

using History = QMap<QString, TitleWatchProgress>;
using HistoryEdit = std::function<void(History&)>;

bool emptyProgress(const TitleWatchProgress& progress) {
    return progress.current.isEmpty() && progress.watched.isEmpty() &&
           progress.offsets.isEmpty() && progress.durations.isEmpty();
}

History parseHistory(const QByteArray& raw) {
    History titles;
    if (raw.isEmpty()) return titles;
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(raw, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        qWarning().noquote() << "mikai: could not read episode history:"
                             << (error.error != QJsonParseError::NoError
                                     ? error.errorString()
                                     : QStringLiteral("expected an object"));
        return titles;
    }
    const QJsonObject root = document.object();
    for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
        if (!it.value().isObject()) {
            continue;
        }
        const QJsonObject record = it.value().toObject();
        TitleWatchProgress progress;
        progress.current = record.value(QStringLiteral("current")).toString();
        const QJsonArray watched = record.value(QStringLiteral("watched")).toArray();
        for (const QJsonValue& value : watched) {
            const QString episode = value.toString();
            if (!episode.isEmpty() && !progress.watched.contains(episode)) {
                progress.watched.append(episode);
            }
        }
        const QJsonObject durations = record.value(QStringLiteral("durations")).toObject();
        for (auto length = durations.constBegin(); length != durations.constEnd(); ++length) {
            const double seconds = length.value().toDouble(-1.0);
            if (!length.key().isEmpty() && seconds > 0.0) {
                progress.durations.insert(length.key(), seconds);
            }
        }
        const QJsonObject offsets = record.value(QStringLiteral("offsets")).toObject();
        for (auto offset = offsets.constBegin(); offset != offsets.constEnd(); ++offset) {
            const double seconds = offset.value().toDouble(-1.0);
            if (!offset.key().isEmpty() && seconds > 0.0) {
                progress.offsets.insert(offset.key(), seconds);
            }
        }
        if (progress.current.isEmpty() && progress.watched.isEmpty() && progress.offsets.isEmpty()) {
            continue;
        }
        titles.insert(it.key(), progress);
    }
    return titles;
}

QByteArray serializeHistory(const History& titles) {
    QJsonObject root;
    for (auto it = titles.constBegin(); it != titles.constEnd(); ++it) {
        QJsonObject record;
        if (!it->current.isEmpty()) {
            record.insert(QStringLiteral("current"), it->current);
        }
        if (!it->watched.isEmpty()) {
            record.insert(QStringLiteral("watched"), QJsonArray::fromStringList(it->watched));
        }
        if (!it->durations.isEmpty()) {
            QJsonObject durations;
            for (auto length = it->durations.constBegin(); length != it->durations.constEnd();
                 ++length) {
                durations.insert(length.key(), length.value());
            }
            record.insert(QStringLiteral("durations"), durations);
        }
        if (!it->offsets.isEmpty()) {
            QJsonObject offsets;
            for (auto offset = it->offsets.constBegin(); offset != it->offsets.constEnd();
                 ++offset) {
                offsets.insert(offset.key(), offset.value());
            }
            record.insert(QStringLiteral("offsets"), offsets);
        }
        if (record.isEmpty()) {
            continue;
        }
        root.insert(it.key(), record);
    }
    return root.isEmpty() ? QByteArray{} : QJsonDocument(root).toJson(QJsonDocument::Compact);
}

class HistoryWriter {
public:
    static HistoryWriter& instance() {
        static HistoryWriter writer;
        return writer;
    }

    struct Entry {
        History titles;
        std::vector<HistoryEdit> pending;
    };

    // Lock the whole update, including cache admission and marking the new
    // state dirty. Instances sharing a key see the same parsed document.
    auto lock() { return std::unique_lock(mutex_); }

    Entry& entry(const QString& key) {
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            it = entries_.insert(key, Entry{parseHistory(read(key)), {}});
        }
        return it.value();
    }

    // Routine progress may follow several times within one viewing session.
    // Explicit history edits can advance the next write without postponing it.
    void apply(const QString& key, HistoryEdit edit, int delayMs = 500) {
        auto& state = entry(key);
        edit(state.titles);
        state.pending.push_back(std::move(edit));
        schedule(delayMs);
    }

    void schedule(int delayMs) {
        auto* app = QCoreApplication::instance();
        if (app == nullptr) return;
        queuedDelayMs_ = queuedDelayMs_ == 0 ? delayMs : qMin(queuedDelayMs_, delayMs);
        if (timerQueued_) return;
        timerQueued_ = true;
        QMetaObject::invokeMethod(app, [this, app] {
            const auto lock = this->lock();
            timerQueued_ = false;
            const int delay = std::exchange(queuedDelayMs_, 0);
            if (delay == 0) return;
            if (!timer_) {
                auto* timer = new QTimer(app);
                timer->setSingleShot(true);
                QObject::connect(timer, &QTimer::timeout, app, [this] { flush(); });
                QObject::connect(app, &QCoreApplication::aboutToQuit, app, [this] { flush(); });
                timer_ = timer;
            }
            if (!timer_->isActive() || timer_->remainingTime() > delay) timer_->start(delay);
        }, Qt::QueuedConnection);
    }

    void flush() {
        const auto lock = this->lock();
        auto* app = QCoreApplication::instance();
        if (app == nullptr) return;
        queuedDelayMs_ = 0;
        if (QThread::currentThread() == app->thread() && timer_) timer_->stop();

        for (auto it = entries_.begin(); it != entries_.end();) {
            if (it->pending.empty() || commit(it.key(), *it)) {
                it = entries_.erase(it);
            } else {
                ++it;
                if (!QCoreApplication::closingDown()) schedule(1000);
            }
        }
    }

private:
    static bool commit(const QString& key, Entry& state) {
        const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (folder.isEmpty() || !QDir().mkpath(folder)) return false;
        QLockFile lock(QDir(folder).filePath(QStringLiteral("watch_history.lock")));
        lock.setStaleLockTime(0);
        if (!lock.tryLock(150)) return false;

        // Resolve overlapping edits in commit order. Each edit touches only
        // its own fields, apart from explicit title removal and store clear.
        History merged = parseHistory(read(key));
        for (const auto& edit : state.pending) edit(merged);
        state.titles = merged;
        QSettings settings;
        return write(key, serializeHistory(merged), settings);
    }

    static QString filePath(const QString& key) {
        if (key != defaultKey()) return {};
        const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        return dataDir.isEmpty() ? QString{} : QDir(dataDir).filePath(QStringLiteral("watch_history.json"));
    }

    static QByteArray read(const QString& key) {
        const QString path = filePath(key);
        if (!path.isEmpty()) {
            for (const QString& candidate : {path, path + QStringLiteral(".bak")}) {
                QFile file(candidate);
                if (file.open(QIODevice::ReadOnly)) {
                    const QByteArray bytes = file.readAll();
                    if (QJsonDocument::fromJson(bytes).isObject()) return bytes;
                }
            }
        }
        QSettings settings;
        settings.sync();
        return settings.value(key).toString().toUtf8();
    }

    static bool writeFile(const QString& path, const QByteArray& bytes) {
        QSaveFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
    }

    static bool removeFile(const QString& path) {
        return !QFileInfo::exists(path) || QFile::remove(path);
    }

    static bool write(const QString& key, const QByteArray& bytes, QSettings& settings) {
        const QString path = filePath(key);
        bool saved = true;
        if (path.isEmpty()) {
            if (bytes.isEmpty()) settings.remove(key);
            else settings.setValue(key, QString::fromUtf8(bytes));
        } else if (bytes.isEmpty()) {
            // An empty primary masks a legacy QSettings value if the legacy
            // store is unavailable. A clear also retires the recovery copy.
            saved = removeFile(path + QStringLiteral(".bak")) &&
                    writeFile(path, QByteArrayLiteral("{}"));
        } else {
            saved = QDir().mkpath(QFileInfo(path).absolutePath());
            if (saved) {
                QFile existing(path);
                if (existing.open(QIODevice::ReadOnly)) {
                    const QByteArray previous = existing.readAll();
                    existing.close();
                    // Preserve a valid recovery copy when the primary is corrupt.
                    if (QJsonDocument::fromJson(previous).isObject()) {
                        writeFile(path + QStringLiteral(".bak"), previous);
                    }
                }
                saved = writeFile(path, bytes);
            }
        }
        if (saved && !path.isEmpty() && settings.contains(key)) settings.remove(key);
        settings.sync();
        if (!saved || (path.isEmpty() && settings.status() != QSettings::NoError)) {
            qWarning().noquote() << "mikai: could not persist episode history:" << key;
            return false;
        }
        return true;
    }

    std::mutex mutex_;
    QHash<QString, Entry> entries_;
    QPointer<QTimer> timer_;
    bool timerQueued_ = false;
    int queuedDelayMs_ = 0;
};

}  // namespace

void WatchHistory::flushHistoryWrites() {
    HistoryWriter::instance().flush();
}

WatchHistory::WatchHistory(const QString& settingsKey)
    : key_(settingsKey.isEmpty() ? defaultKey() : settingsKey) {}

TitleWatchProgress WatchHistory::progress(const QString& ref) const {
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    auto& titles = writer.entry(key_).titles;
    return titles.value(ref);
}

QMap<QString, TitleWatchProgress> WatchHistory::entries() const {
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    return writer.entry(key_).titles;
}

void WatchHistory::removeTitle(const QString& ref) {
    if (ref.isEmpty()) return;
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    writer.apply(key_, [ref](History& titles) { titles.remove(ref); });
}

QString WatchHistory::current(const QString& ref) const {
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    auto& titles = writer.entry(key_).titles;
    const auto it = titles.constFind(ref);
    return it != titles.constEnd() ? it->current : QString();
}

bool WatchHistory::isWatched(const QString& ref, const QString& episode) const {
    if (episode.isEmpty()) {
        return false;
    }
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    auto& titles = writer.entry(key_).titles;
    const auto it = titles.constFind(ref);
    return it != titles.constEnd() && it->watched.contains(episode);
}

void WatchHistory::setCurrent(const QString& ref, const QString& episode) {
    if (ref.isEmpty() || episode.isEmpty()) {
        return;
    }
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    const auto& titles = writer.entry(key_).titles;
    const auto existing = titles.constFind(ref);
    if (existing != titles.cend() && existing->current == episode) return;
    writer.apply(key_, [ref, episode](History& current) { current[ref].current = episode; });
}

void WatchHistory::setWatched(const QString& ref, const QString& episode, bool watched) {
    if (ref.isEmpty() || episode.isEmpty()) return;
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    writer.apply(key_, [ref, episode, watched](History& titles) {
        setWatchedLocked(titles, ref, episode, watched);
    });
}

void WatchHistory::setWatchedLocked(History& titles, const QString& ref, const QString& episode, bool watched) {
    auto it = titles.find(ref);
    if (watched) {
        if (it == titles.end()) it = titles.insert(ref, TitleWatchProgress{});
        if (!it->watched.contains(episode)) it->watched.append(episode);
        it->offsets.remove(episode);
        it->durations.remove(episode);
    } else if (it != titles.end()) {
        it->watched.removeAll(episode);
        if (emptyProgress(*it)) titles.erase(it);
    }
}

void WatchHistory::setEpisodesWatched(const QString& ref, const QStringList& episodes,
                                      bool watched) {
    if (ref.isEmpty() || episodes.isEmpty()) return;
    QStringList requested = episodes;
    requested.removeAll(QString{});
    requested.removeDuplicates();
    if (requested.isEmpty()) return;
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    writer.apply(key_, [ref, requested, watched](History& titles) {
        for (const auto& episode : requested) setWatchedLocked(titles, ref, episode, watched);
    });
}

void WatchHistory::clear() {
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    writer.apply(key_, [](History& titles) { titles.clear(); });
}

double WatchHistory::offset(const QString& ref, const QString& episode) const {
    if (ref.isEmpty() || episode.isEmpty()) {
        return 0.0;
    }
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    auto& titles = writer.entry(key_).titles;
    const auto it = titles.constFind(ref);
    if (it == titles.constEnd()) {
        return 0.0;
    }
    // A watched episode is not resumed, even if an offset survived an older
    // build that did not clear it.
    if (it->watched.contains(episode)) {
        return 0.0;
    }
    return it->offsets.value(episode, 0.0);
}

double WatchHistory::duration(const QString& ref, const QString& episode) const {
    if (ref.isEmpty() || episode.isEmpty()) {
        return 0.0;
    }
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    auto& titles = writer.entry(key_).titles;
    const auto it = titles.constFind(ref);
    if (it == titles.constEnd() || it->watched.contains(episode)) {
        return 0.0;
    }
    return it->durations.value(episode, 0.0);
}

void WatchHistory::clearOffset(const QString& ref, const QString& episode) {
    if (ref.isEmpty() || episode.isEmpty()) {
        return;
    }
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    writer.apply(key_, [ref, episode](History& titles) {
        auto it = titles.find(ref);
        if (it == titles.end()) return;
        it->offsets.remove(episode);
        it->durations.remove(episode);
        if (emptyProgress(*it)) titles.erase(it);
    });
}

void WatchHistory::setOffset(const QString& ref, const QString& episode, double position,
                             double duration) {
    if (ref.isEmpty() || episode.isEmpty()) {
        return;
    }
    if (!std::isfinite(position) || !std::isfinite(duration) || position < 0.0) {
        return;
    }
    // Finishing a stream without an end-of-file event (a live HLS edge, a
    // dropped connection at the credits) has to count as watched too, which is
    // why the threshold lives here and not only in the ended handler.
    if (duration > 0.0 && position >= duration * 0.9) {
        setWatched(ref, episode, true);
        return;
    }
    // Under half a minute there is nothing worth resuming; the beginning is
    // where the episode would start anyway.
    constexpr double kResumeFloorSeconds = 30.0;
    if (position < kResumeFloorSeconds) {
        // Callers suppress progress while a resume decision is pending. An
        // actual position near the beginning invalidates a previous offset.
        clearOffset(ref, episode);
        return;
    }
    auto& writer = HistoryWriter::instance();
    const auto lock = writer.lock();
    const auto& titles = writer.entry(key_).titles;
    const auto existing = titles.constFind(ref);
    if (existing != titles.cend() && (existing->watched.contains(episode) ||
        (qFuzzyCompare(existing->offsets.value(episode, -1.0), position) &&
         (duration <= 0.0 || qFuzzyCompare(existing->durations.value(episode), duration))))) return;

    constexpr int kProgressFlushDelayMs = 15 * 1000;
    writer.apply(key_, [ref, episode, position, duration](History& current) {
        auto& progress = current[ref];
        if (progress.watched.contains(episode)) return;
        progress.offsets.insert(episode, position);
        if (duration > 0.0) progress.durations.insert(episode, duration);
    }, kProgressFlushDelayMs);
}

}  // namespace mikai::app

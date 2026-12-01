#include "CastDialog.hpp"

#include "../../backend/Downloads.hpp"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkInterface>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <utility>

namespace mplayer::cast {
namespace {

QString environmentParent() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("cast"));
}

QString environmentPython(const QString& directory) {
#ifdef Q_OS_WIN
    return QDir(directory).filePath(QStringLiteral("Scripts/python.exe"));
#else
    return QDir(directory).filePath(QStringLiteral("bin/python"));
#endif
}

QString installedEnvironment() { return QDir(environmentParent()).filePath(QStringLiteral("chromecast-14.1.1")); }

QString hostPython() {
    auto result = QStandardPaths::findExecutable(QStringLiteral("python3"));
    if (result.isEmpty()) result = QStandardPaths::findExecutable(QStringLiteral("python"));
    return result;
}

bool lanAddress(const QHostAddress& address) {
    if (address.protocol() != QAbstractSocket::IPv4Protocol || address.isLoopback()) return false;
    const auto ip = address.toIPv4Address();
    return (ip >> 24) == 10 || (ip >> 20) == 0xAC1 || (ip >> 16) == 0xC0A8 ||
           (ip >> 16) == 0xA9FE || (ip >> 22) == 0x191;
}

} // namespace

struct CastDialog::Preparation {
    std::atomic_bool cancelled = false;
    std::atomic_int stage = 0;
    std::shared_ptr<QTemporaryDir> files;
    PreparedMedia result;
};

CastDialog::CastDialog(Source source, QWindow* owner)
    : QDialog(nullptr), source_(std::move(source)), lan_(this) {
    setWindowTitle(tr("Play on another device"));
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    winId();
    if (owner && windowHandle()) windowHandle()->setTransientParent(owner);
    setMinimumWidth(530);
    source_.position = std::isfinite(source_.position)
        ? std::clamp(source_.position, 0.0, std::max(0.0, source_.duration - 0.1)) : 0;

    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout;
    interfaces_ = new QComboBox(this);
    for (const auto& interface : QNetworkInterface::allInterfaces()) {
        if (!interface.flags().testFlag(QNetworkInterface::IsUp) ||
            !interface.flags().testFlag(QNetworkInterface::IsRunning)) continue;
        for (const auto& entry : interface.addressEntries()) {
            const auto address = entry.ip();
            if (lanAddress(address) && interfaces_->findData(address.toString()) < 0)
                interfaces_->addItem(tr("%1 · %2").arg(interface.humanReadableName(), address.toString()),
                                     address.toString());
        }
    }
    form->addRow(tr("Local network"), interfaces_);
    mode_ = new QComboBox(this);
    if (!localMp4(source_.url).isEmpty())
        mode_->addItem(tr("Original MP4"), int(VideoMode::OriginalMp4));
    mode_->addItem(tr("Compatible video · H.264 / AAC"), int(VideoMode::Compatible));
    if (!source_.hdr && supportsOfflineAnimeJanai(source_.animeJanai) &&
        (QUrl(source_.url).isLocalFile() || QFileInfo(source_.url).isFile()))
        mode_->addItem(tr("Apply active AnimeJaNai / RIFE"), int(VideoMode::AnimeJanai));
    form->addRow(tr("Video"), mode_);
    layout->addLayout(form);

    auto* actions = new QHBoxLayout;
    prepare_ = new QPushButton(tr("Start sharing"), this);
    stop_ = new QPushButton(tr("Stop sharing"), this);
    actions->addWidget(prepare_);
    actions->addWidget(stop_);
    actions->addStretch();
    layout->addLayout(actions);
    status_ = new QLabel(interfaces_->count() ? tr("The receiver and PC must use the same local network.")
                                             : tr("No active private IPv4 network was found."), this);
    status_->setWordWrap(true);
    layout->addWidget(status_);

    auto* chromecast = new QGroupBox(QStringLiteral("Chromecast"), this);
    auto* castLayout = new QVBoxLayout(chromecast);
    auto* deviceRow = new QHBoxLayout;
    devices_ = new QComboBox(chromecast);
    devices_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    devices_->setMinimumContentsLength(18);
    scan_ = new QPushButton(tr("Find devices"), chromecast);
    installSupport_ = new QPushButton(tr("Set up Chromecast"), chromecast);
    deviceRow->addWidget(devices_, 1);
    deviceRow->addWidget(scan_);
    deviceRow->addWidget(installSupport_);
    castLayout->addLayout(deviceRow);
    auto* castActions = new QHBoxLayout;
    load_ = new QPushButton(tr("Play on TV"), chromecast);
    playPause_ = new QPushButton(tr("Pause"), chromecast);
    stopCast_ = new QPushButton(tr("Stop casting"), chromecast);
    castActions->addWidget(load_);
    castActions->addWidget(playPause_);
    castActions->addWidget(stopCast_);
    castActions->addStretch();
    castLayout->addLayout(castActions);
    seek_ = new QSlider(Qt::Horizontal, chromecast);
    seek_->setAccessibleName(tr("Seek on Chromecast"));
    seek_->setRange(0, 1000);
    castLayout->addWidget(seek_);
    castStatus_ = new QLabel(chromecast);
    castStatus_->setWordWrap(true);
    castLayout->addWidget(castStatus_);
    layout->addWidget(chromecast);

    auto* airPlay = new QGroupBox(tr("iPad / AirPlay"), this);
    auto* airLayout = new QVBoxLayout(airPlay);
    auto* airDescription = new QLabel(tr("Open this link in Safari on your iPad. Use the video’s AirPlay control to select an AirPlay receiver."), airPlay);
    airDescription->setWordWrap(true);
    airLayout->addWidget(airDescription);
    auto* linkRow = new QHBoxLayout;
    page_ = new QLineEdit(airPlay);
    page_->setReadOnly(true);
    page_->setAccessibleName(tr("iPad playback link"));
    copy_ = new QPushButton(tr("Copy link"), airPlay);
    linkRow->addWidget(page_, 1);
    linkRow->addWidget(copy_);
    airLayout->addLayout(linkRow);
    qr_ = new QLabel(airPlay);
    qr_->setAccessibleName(tr("Scan the playback link on iPad"));
    qr_->hide();
    airLayout->addWidget(qr_, 0, Qt::AlignHCenter);
    layout->addWidget(airPlay);
    auto* close = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(close);

    connect(prepare_, &QPushButton::clicked, this, &CastDialog::startShare);
    connect(stop_, &QPushButton::clicked, this, &CastDialog::stopShare);
    connect(copy_, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(page_->text());
        status_->setText(tr("Playback link copied."));
    });
    connect(scan_, &QPushButton::clicked, this, &CastDialog::scan);
    connect(interfaces_, &QComboBox::currentIndexChanged, this, [this] {
        stopSender();
        updateControls();
    });
    connect(installSupport_, &QPushButton::clicked, this, &CastDialog::installCastSupport);
    connect(devices_, &QComboBox::currentIndexChanged, this, [this] { updateControls(); });
    connect(load_, &QPushButton::clicked, this, [this] {
        if (lan_.mediaUrl().isEmpty() || devices_->currentIndex() < 0) return;
        loading_ = true;
        castStatus_->setText(tr("Opening the video on the receiver…"));
        send({{QStringLiteral("action"), QStringLiteral("load")},
              {QStringLiteral("device"), devices_->currentData().toString()},
              {QStringLiteral("url"), lan_.mediaUrl().toString()},
              {QStringLiteral("title"), source_.title.left(200)},
              {QStringLiteral("position"), source_.position}});
        updateControls();
    });
    connect(playPause_, &QPushButton::clicked, this, [this] {
        send({{QStringLiteral("action"), playing_ ? QStringLiteral("pause") : QStringLiteral("play")}});
    });
    connect(stopCast_, &QPushButton::clicked, this, [this] {
        send({{QStringLiteral("action"), QStringLiteral("stop")}});
    });
    const auto requestSeek = [this] {
        const double duration = seek_->property("duration").toDouble();
        if (duration > 0)
            send({{QStringLiteral("action"), QStringLiteral("seek")},
                  {QStringLiteral("position"), duration * seek_->value() / seek_->maximum()}});
    };
    connect(seek_, &QSlider::sliderReleased, this, requestSeek);
    connect(seek_, &QSlider::valueChanged, this, [this, requestSeek] {
        if (!seek_->isSliderDown()) requestSeek();
    });

    qrProcess_.setProcessEnvironment(mikai::backend::hostToolEnvironment());
    qrProcess_.setStandardErrorFile(QProcess::nullDevice());
    connect(&qrProcess_, &QProcess::finished, this, [this](int result, QProcess::ExitStatus exit) {
        const auto png = qrProcess_.readAllStandardOutput();
        if (result == 0 && exit == QProcess::NormalExit && !page_->text().isEmpty() &&
            png.size() < 64 * 1024) {
            QPixmap image;
            if (image.loadFromData(png, "PNG")) {
                qr_->setPixmap(image);
                qr_->show();
            }
        }
    });
    sender_.setProcessEnvironment(mikai::backend::hostToolEnvironment());
    sender_.setStandardErrorFile(QProcess::nullDevice());
    setup_.setProcessEnvironment(mikai::backend::hostToolEnvironment());
    setup_.setStandardOutputFile(QProcess::nullDevice());
    setup_.setStandardErrorFile(QProcess::nullDevice());
    connect(&sender_, &QProcess::readyReadStandardOutput, this, &CastDialog::readSender);
    connect(&sender_, &QProcess::finished, this, [this] {
        senderReady_ = false;
        loading_ = false;
        casting_ = false;
        if (!closing_) castStatus_->setText(tr("Chromecast discovery ended. Find devices again to reconnect."));
        updateControls();
    });
    connect(&sender_, &QProcess::errorOccurred, this, [this] {
        if (!closing_) castStatus_->setText(tr("The Chromecast sender could not be started."));
    });

    refresh_.setInterval(900);
    connect(&refresh_, &QTimer::timeout, this, [this] {
        if (preparation_ && !preparation_->cancelled.load()) {
            const int stage = preparation_->stage.load();
            if (stage == 1) status_->setText(tr("Downloading the verified encoder…"));
            if (stage == 2) status_->setText(tr("Applying AnimeJaNai / RIFE…"));
            if (stage == 3) status_->setText(tr("Preparing the complete video for the receiver…"));
        }
        if (!senderReady_ || loading_) return;
        send({{QStringLiteral("action"), casting_ ? QStringLiteral("status") : QStringLiteral("devices")}});
    });
    refresh_.start();
    updateControls();
}

CastDialog::~CastDialog() {
    closing_ = true;
    if (preparation_) preparation_->cancelled.store(true);
    stopSender();
    lan_.stop();
    if (qrProcess_.state() != QProcess::NotRunning) {
        qrProcess_.kill();
        qrProcess_.waitForFinished(350);
    }
    if (setup_.state() != QProcess::NotRunning) {
        setup_.kill();
        setup_.waitForFinished(750);
    }
    if (!partialEnvironment_.isEmpty()) QDir(partialEnvironment_).removeRecursively();
}

void CastDialog::startShare() {
    if (preparation_ || interfaces_->currentIndex() < 0) return;
    auto request = std::make_shared<Preparation>();
    request->files = std::make_shared<QTemporaryDir>();
    if (!request->files->isValid()) {
        status_->setText(tr("A temporary media directory could not be created."));
        return;
    }
    preparation_ = request;
    status_->setText(tr("Preparing to share…"));
    const auto address = QHostAddress(interfaces_->currentData().toString());
    const auto mode = VideoMode(mode_->currentData().toInt());
    auto* worker = QThread::create([request, source = source_, mode] {
        request->result = prepareMedia(source, mode, request->files->path(),
            request->cancelled, [request](int stage) { request->stage.store(stage); });
    });
    connect(worker, &QThread::finished, this, [this, request, address] {
        if (request != preparation_) return;
        preparation_.reset();
        if (!request->cancelled.load()) {
            QString error = request->result.error;
            if (!request->result.path.isEmpty() && lan_.start(address, request->result.path, &error)) {
                currentFiles_ = request->files;
                page_->setText(lan_.pageUrl(source_.position).toString());
                updateQr(page_->text());
                status_->setText(tr("Ready to play on Chromecast or iPad."));
            } else {
                status_->setText(error);
            }
        }
        updateControls();
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
    updateControls();
}

void CastDialog::updateQr(const QString& url) {
    const auto program = QStandardPaths::findExecutable(QStringLiteral("qrencode"));
    if (program.isEmpty() || qrProcess_.state() != QProcess::NotRunning) return;
    qrProcess_.start(program, {QStringLiteral("-t"), QStringLiteral("PNG"),
                               QStringLiteral("-s"), QStringLiteral("4"),
                               QStringLiteral("-o"), QStringLiteral("-")});
    qrProcess_.write(url.toUtf8());
    qrProcess_.closeWriteChannel();
    QTimer::singleShot(4000, &qrProcess_, [this, url] {
        if (page_->text() == url && qrProcess_.state() != QProcess::NotRunning)
            qrProcess_.kill();
    });
}

void CastDialog::stopShare() {
    if (preparation_) {
        preparation_->cancelled.store(true);
    }
    stopSender();
    lan_.stop();
    currentFiles_.reset();
    page_->clear();
    qr_->hide();
    status_->setText(tr("Sharing stopped."));
    updateControls();
}

QString CastDialog::python() const {
    const QString directory = installedEnvironment();
    if (!QFileInfo::exists(QDir(directory).filePath(QStringLiteral("ready")))) return {};
    const auto program = environmentPython(directory);
    return QFileInfo::exists(program) ? program : QString();
}

void CastDialog::installCastSupport() {
    if (settingUp_) return;
    const auto program = hostPython();
    if (program.isEmpty()) {
        castStatus_->setText(tr("Install Python 3.11 or newer and make it available on PATH."));
        return;
    }

    if (!QDir().mkpath(environmentParent())) {
        castStatus_->setText(tr("The Chromecast support directory could not be created."));
        return;
    }
    QTemporaryDir target(QDir(environmentParent()).filePath(QStringLiteral("setup-XXXXXX")));
    if (!target.isValid()) return;
    target.setAutoRemove(false);
    partialEnvironment_ = target.path();
    settingUp_ = true;
    setup_.disconnect(this);
    auto finish = [this](bool ok) {
        setup_.disconnect(this);
        const auto temporary = std::exchange(partialEnvironment_, {});
        if (ok) {
            QFile ready(QDir(temporary).filePath(QStringLiteral("ready")));
            ok = ready.open(QIODevice::WriteOnly);
            ready.close();
            if (ok) {
                const auto installed = installedEnvironment();
                ok = QDir().rename(temporary, installed) || !python().isEmpty();
            }
        }
        if (QFileInfo::exists(temporary)) QDir(temporary).removeRecursively();
        settingUp_ = false;
        if (!closing_) {
            castStatus_->setText(ok ? tr("Chromecast support is ready.")
                                    : tr("Chromecast setup failed. Check Python 3.11+, pip and Internet access."));
            if (ok) scan();
            updateControls();
        }
    };
    connect(&setup_, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) finish(false);
    });
    connect(&setup_, &QProcess::finished, this, [this, finish, creating = true](int rc, QProcess::ExitStatus state) mutable {
        if (rc != 0 || state != QProcess::NormalExit) { finish(false); return; }
        if (!creating) { finish(true); return; }
        creating = false;
        setup_.start(environmentPython(partialEnvironment_), {
            QStringLiteral("-I"), QStringLiteral("-m"), QStringLiteral("pip"),
            QStringLiteral("--isolated"), QStringLiteral("install"), QStringLiteral("--no-input"),
            QStringLiteral("--disable-pip-version-check"), QStringLiteral("--only-binary=:all:"),
            QStringLiteral("--index-url"), QStringLiteral("https://pypi.org/simple"),
            QStringLiteral("PyChromecast==14.1.1")});
    });
    QTimer::singleShot(180000, &setup_, [this, current = partialEnvironment_] {
        if (partialEnvironment_ == current && setup_.state() != QProcess::NotRunning) setup_.kill();
    });
    castStatus_->setText(tr("Setting up Chromecast support…"));
    setup_.start(program, {QStringLiteral("-I"), QStringLiteral("-m"), QStringLiteral("venv"),
                          partialEnvironment_});
    updateControls();
}

void CastDialog::scan() {
    if (senderReady_) {
        send({{QStringLiteral("action"), QStringLiteral("devices")}});
        return;
    }
    if (sender_.state() != QProcess::NotRunning) return;
    if (python().isEmpty()) {
        castStatus_->setText(tr("Set up Chromecast support to find devices."));
        return;
    }
    startSender();
}

void CastDialog::startSender() {
    QFile script(QStringLiteral(":/mikai/cast/chromecast.py"));
    if (!script.open(QIODevice::ReadOnly)) {
        castStatus_->setText(tr("The Chromecast sender is missing."));
        return;
    }
    castStatus_->setText(tr("Looking for Chromecast devices…"));
    senderBuffer_.clear();
    sender_.start(python(), {QStringLiteral("-I"), QStringLiteral("-u"), QStringLiteral("-c"),
                             QString::fromUtf8(script.readAll()), interfaces_->currentData().toString()});
}

void CastDialog::send(const QJsonObject& command) {
    if (sender_.state() != QProcess::Running || sender_.bytesToWrite() > 16384) return;
    sender_.write(QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n');
}

void CastDialog::readSender() {
    senderBuffer_ += sender_.readAllStandardOutput();
    if (senderBuffer_.size() > 256 * 1024) { sender_.kill(); return; }
    auto lineEnd = senderBuffer_.indexOf('\n');
    while (lineEnd >= 0) {
        const auto event = QJsonDocument::fromJson(senderBuffer_.first(lineEnd)).object();
        senderBuffer_.remove(0, lineEnd + 1);
        acceptEvent(event);
        lineEnd = senderBuffer_.indexOf('\n');
    }
}

void CastDialog::acceptEvent(const QJsonObject& event) {
    const auto kind = event.value(QStringLiteral("event")).toString();
    if (kind == QLatin1String("ready")) {
        senderReady_ = true;
        scan();
    } else if (kind == QLatin1String("devices")) {
        const auto remembered = devices_->currentData();
        const auto available = event.value(QStringLiteral("devices")).toArray();
        devices_->blockSignals(true);
        devices_->clear();
        for (const auto& value : available) {
            const auto device = value.toObject();
            devices_->addItem(device.value(QStringLiteral("name")).toString().left(120),
                              device.value(QStringLiteral("id")).toString());
        }
        int index = devices_->findData(remembered);
        if (index >= 0) devices_->setCurrentIndex(index);
        devices_->blockSignals(false);
        if (!casting_ && !loading_)
            castStatus_->setText(devices_->count() ? tr("Select a Chromecast receiver.")
                                                  : tr("No Chromecast receivers found yet."));
    } else if (kind == QLatin1String("status") || kind == QLatin1String("loaded")) {
        casting_ = event.value(QStringLiteral("active")).toBool();
        playing_ = event.value(QStringLiteral("state")).toString() != QLatin1String("PAUSED");
        const double duration = event.value(QStringLiteral("duration")).toDouble();
        seek_->setProperty("duration", duration);
        if (duration > 0 && !seek_->isSliderDown()) {
            const double position = event.value(QStringLiteral("position")).toDouble();
            const QSignalBlocker block(seek_);
            seek_->setValue(int(std::clamp(position / duration, 0.0, 1.0) * seek_->maximum()));
        }
        if (kind == QLatin1String("loaded")) {
            loading_ = false;
            if (casting_) emit chromecastStarted();
        }
        castStatus_->setText(casting_ ? (playing_ ? tr("Playing on Chromecast.")
                                                 : tr("Chromecast paused."))
                                     : tr("Chromecast playback ended."));
    } else if (kind == QLatin1String("error")) {
        loading_ = false;
        if (event.value(QStringLiteral("code")) == QLatin1String("deviceMissing")) {
            castStatus_->setText(tr("That Chromecast is no longer available. Find devices again."));
            updateControls();
            return;
        }
        castStatus_->setText(tr("The Chromecast did not accept the video. Check that the TV can reach the selected PC address and try compatible video."));
    }
    updateControls();
}

void CastDialog::stopSender() {
    if (sender_.state() == QProcess::Running) {
        send({{QStringLiteral("action"), QStringLiteral("quit")}});
        sender_.closeWriteChannel();
        if (!sender_.waitForFinished(650)) {
            sender_.kill();
            sender_.waitForFinished(350);
        }
    } else if (sender_.state() != QProcess::NotRunning) {
        sender_.kill();
        sender_.waitForFinished(350);
    }
    senderReady_ = false;
    casting_ = false;
    loading_ = false;
    devices_->clear();
}

void CastDialog::updateControls() {
    const bool ready = !lan_.mediaUrl().isEmpty();
    const bool busy = preparation_ || ready;
    prepare_->setEnabled(!busy && interfaces_->count());
    mode_->setEnabled(!busy);
    interfaces_->setEnabled(!busy);
    stop_->setEnabled(ready || (preparation_ && !preparation_->cancelled.load()));
    copy_->setEnabled(ready);
    installSupport_->setVisible(python().isEmpty());
    installSupport_->setEnabled(!settingUp_);
    scan_->setEnabled(interfaces_->count() && !settingUp_ && !loading_);
    load_->setEnabled(senderReady_ && ready && devices_->count() && !loading_);
    playPause_->setEnabled(casting_ && !loading_);
    playPause_->setText(playing_ ? tr("Pause") : tr("Resume"));
    stopCast_->setEnabled(casting_ && !loading_);
    seek_->setEnabled(casting_ && !loading_ && seek_->property("duration").toDouble() > 0);
}

} // namespace mplayer::cast

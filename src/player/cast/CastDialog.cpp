#include "CastDialog.hpp"
#ifdef MIKAI_CAST_VLC_WEBSOCKETS
#include "VlcReceiver.hpp"
#endif

#include "../../backend/Downloads.hpp"
#include "../shell/ShellTheme.hpp"
#include <QApplication>
#include <QButtonGroup>
#include <QFrame>
#include <QProgressBar>
#include <QTime>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkInterface>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStandardPaths>
#include <QStyle>
#include <QTemporaryDir>
#include <QThread>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace mplayer::cast {
namespace {

constexpr int kChromecast = 0;
constexpr int kIpad = 1;
constexpr int kAppleTv = 2;

QHash<QThread*, std::function<void()>>& preparationJobs() {
    // Only the GUI thread touches this registry. Each callback retains the
    // cancellation state and temporary files until its worker really finishes.
    static QHash<QThread*, std::function<void()>> jobs;
    return jobs;
}

QString playbackTime(double seconds) {
    const int value = std::isfinite(seconds) ? int(std::clamp(seconds, 0.0, 86399.0)) : 0;
    return QTime(0, 0).addSecs(value).toString(value >= 3600 ? QStringLiteral("h:mm:ss")
                                                             : QStringLiteral("m:ss"));
}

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

QUrl vlcAddress(const QString& entered) {
    const auto text = entered.trimmed();
    if (text.isEmpty()) return {};
    const auto url = QUrl(text.contains(QStringLiteral("://")) ? text : QStringLiteral("http://") + text);
    if (!url.isValid() || url.scheme() != QLatin1String("http") || !url.userInfo().isEmpty() ||
        (url.path() != QString() && url.path() != QLatin1String("/")) || url.hasQuery() || url.hasFragment() ||
        !eligibleLanAddress(QHostAddress(url.host()))) return {};
    return url;
}

} // namespace

struct CastDialog::Preparation {
    std::atomic_bool cancelled = false;
    std::atomic<PreparationPhase> phase = PreparationPhase::Starting;
    std::atomic_int percent = -1;
    std::shared_ptr<QTemporaryDir> files;
    QHostAddress address;
    int destination = kChromecast;
    bool streaming = false;
    PreparedMedia result;
};

CastDialog::CastDialog(Source source, QWindow* owner, std::function<std::optional<double>()> currentPosition,
                       std::function<std::optional<int>()> currentAudioTrack)
    : QDialog(nullptr), source_(std::move(source)), currentPosition_(std::move(currentPosition)),
      currentAudioTrack_(std::move(currentAudioTrack)), lan_(this) {
    setWindowTitle(tr("Play on another device"));
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    winId();
    if (owner && windowHandle()) windowHandle()->setTransientParent(owner);
    setMinimumWidth(480);
    source_.position = std::isfinite(source_.position)
        ? std::clamp(source_.position, 0.0, std::max(0.0, source_.duration - 0.1)) : 0;

    buildUi();
    applyAppearance();
    connect(appleAddress_, &QLineEdit::textChanged, this, [this] { updateControls(); });
#ifdef MIKAI_CAST_VLC_WEBSOCKETS
    vlc_ = new VlcReceiver(this);
    connect(vlc_, &VlcReceiver::playbackStarted, this, [this] {
        loading_ = false;
        applePlaying_ = true;
        status_->setText(tr("Playing in VLC on Apple TV."));
        emit receiverStarted();
        updateControls();
    });
    connect(vlc_, &VlcReceiver::playbackEnded, this, [this] { stopShare(); });
    connect(vlc_, &VlcReceiver::failed, this, [this] {
        loading_ = false;
        applePlaying_ = false;
        status_->setText(tr("Could not start VLC on Apple TV. Check the address and enable Remote Playback in VLC."));
        preparationFailed_ = true;
        updateControls();
    });
#endif
    connect(&shell::accentNotifier(), &shell::AccentNotifier::changed, this, &CastDialog::applyAppearance);
    connect(&shell::cornerRadiusNotifier(), &shell::CornerRadiusNotifier::changed, this, &CastDialog::applyAppearance);

    connect(prepare_, &QPushButton::clicked, this, &CastDialog::startShare);
    connect(stop_, &QPushButton::clicked, this, &CastDialog::stopShare);
    connect(copy_, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(page_->text());
        status_->setText(tr("Playback link copied."));
    });
    connect(scan_, &QPushButton::clicked, this, [this] {
        const QString selected = devices_->currentData().toString();
        if (!selected.isEmpty()) rememberedDeviceId_ = selected;
        // A receiver can disappear without sending a goodbye. A new helper
        // starts with a fresh mDNS cache instead of replaying the old results.
        stopSender();
        scan();
    });
    connect(devices_, &QComboBox::activated, this, [this] {
        rememberedDeviceId_ = devices_->currentData().toString();
    });
    connect(interfaces_, &QComboBox::currentIndexChanged, this, [this] {
        stopSender();
        if (destinations_->checkedId() == kChromecast && !python().isEmpty()) scan();
        updateControls();
    });
    connect(installSupport_, &QPushButton::clicked, this, &CastDialog::installCastSupport);
    connect(devices_, &QComboBox::currentIndexChanged, this, [this] { updateControls(); });
    connect(destinations_, &QButtonGroup::idClicked, this, [this](int route) {
        if (route == kChromecast && !python().isEmpty()) scan();
        if (route == kIpad && qr_->pixmap().isNull() && !page_->text().isEmpty())
            updateQr(page_->text());
        updateControls();
        resize(width(), sizeHint().height());
    });
    connect(playPause_, &QPushButton::clicked, this, [this] {
        send({{QStringLiteral("action"), playing_ ? QStringLiteral("pause") : QStringLiteral("play")}});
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
        if (closing_) return;
        if (qrUrl_ != page_->text()) {
            if (!page_->text().isEmpty()) updateQr(page_->text());
            return;
        }
        if (result == 0 && exit == QProcess::NormalExit && !qrUrl_.isEmpty() &&
            qrUrl_ == page_->text() && png.size() < 64 * 1024) {
            QPixmap image;
            if (image.loadFromData(png, "PNG")) {
                qr_->setPixmap(image);
                updateControls();
                resize(width(), sizeHint().height());
            }
        }
    });
    setup_.setProcessEnvironment(mikai::backend::hostToolEnvironment());
    setup_.setStandardOutputFile(QProcess::nullDevice());
    setup_.setStandardErrorFile(QProcess::nullDevice());

    refresh_.setInterval(900);
    connect(&refresh_, &QTimer::timeout, this, [this] {
        if (preparation_ && !preparation_->cancelled.load() && lan_.mediaUrl().isEmpty()) {
            if (preparation_->streaming) {
                const auto playlist = preparation_->files->filePath(QString::fromLatin1(kStreamPlaylist));
                if (streamHasInitialBuffer(playlist)) publishMedia(playlist);
            }
            const auto phase = preparation_->phase.load();
            const int percent = preparation_->percent.load();
            if (phase == PreparationPhase::Downloading) status_->setText(tr("Downloading the verified encoder…"));
            if (phase == PreparationPhase::ApplyingAnimeJanai) status_->setText(tr("Applying AnimeJaNai / RIFE…"));
            if (lan_.mediaUrl().isEmpty() && !preparation_->cancelled.load()) {
                if (phase == PreparationPhase::Converting) status_->setText(tr("Preparing a compatible video…"));
                if (phase == PreparationPhase::Buffering) status_->setText(tr("Buffering the first few seconds…"));
            }
            progress_->setRange(0, percent < 0 ? 0 : 100);
            if (percent >= 0) progress_->setValue(percent);
        }
        if (!senderReady_ || loading_ || destinations_->checkedId() != kChromecast) return;
        send({{QStringLiteral("action"), casting_ ? QStringLiteral("status") : QStringLiteral("devices")}});
    });
    refresh_.start();
    updateControls();
    resize(525, sizeHint().height());
    if (interfaces_->count() && !python().isEmpty())
        QTimer::singleShot(0, this, &CastDialog::scan);
}

void CastDialog::buildUi() {
    setObjectName(QStringLiteral("castDialog"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 20, 22, 18);
    layout->setSpacing(12);

    auto* title = new QLabel(tr("Play on another device"), this);
    title->setObjectName(QStringLiteral("castTitle"));
    layout->addWidget(title);

    if (!source_.title.isEmpty()) {
        auto* media = new QLabel(this);
        media->setTextFormat(Qt::PlainText);
        media->setObjectName(QStringLiteral("castSecondary"));
        media->setText(media->fontMetrics().elidedText(source_.title, Qt::ElideMiddle, 420));
        media->setToolTip(source_.title.toHtmlEscaped());
        layout->addWidget(media);
    }

    destinations_ = new QButtonGroup(this);
    auto* tabs = new QHBoxLayout;
    tabs->setSpacing(8);
    auto* television = new QPushButton(QStringLiteral("Chromecast"), this);
    auto* apple = new QPushButton(tr("Apple TV"), this);
    auto* ipad = new QPushButton(tr("iPad"), this);
    ipad->setAccessibleName(tr("iPad"));
    for (auto* tab : {television, apple, ipad}) {
        tab->setObjectName(QStringLiteral("castTab"));
        tab->setCheckable(true);
        tabs->addWidget(tab, 1);
    }
    destinations_->addButton(television, kChromecast);
    destinations_->addButton(apple, kAppleTv);
    destinations_->addButton(ipad, kIpad);
    television->setChecked(true);
    layout->addLayout(tabs);

    auto* televisionCard = new QFrame(this);
    televisionCard->setObjectName(QStringLiteral("castCard"));
    receiverPanel_ = televisionCard;
    auto* castLayout = new QVBoxLayout(televisionCard);
    castLayout->setContentsMargins(14, 14, 14, 14);
    castLayout->setSpacing(8);
    auto* deviceRow = new QHBoxLayout;
    devices_ = new QComboBox(receiverPanel_);
    devices_->setAccessibleName(tr("Chromecast receiver"));
    devices_->setPlaceholderText(tr("Choose a Chromecast"));
    devices_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    devices_->setMinimumContentsLength(14);
    scan_ = new QPushButton(tr("Find devices"), receiverPanel_);
    installSupport_ = new QPushButton(tr("Set up Chromecast"), receiverPanel_);
    installSupport_->setObjectName(QStringLiteral("castInstallSupport"));
    deviceRow->addWidget(devices_, 1);
    deviceRow->addWidget(scan_);
    deviceRow->addWidget(installSupport_);
    castLayout->addLayout(deviceRow);

    castStatus_ = new QLabel(receiverPanel_);
    castStatus_->setWordWrap(true);
    castStatus_->setObjectName(QStringLiteral("castSecondary"));
    castLayout->addWidget(castStatus_);

    transport_ = new QWidget(receiverPanel_);
    auto* transportLayout = new QVBoxLayout(transport_);
    transportLayout->setContentsMargins(0, 0, 0, 0);
    transportLayout->setSpacing(6);
    seek_ = new QSlider(Qt::Horizontal, transport_);
    seek_->setAccessibleName(tr("Seek on Chromecast"));
    seek_->setRange(0, 1000);
    transportLayout->addWidget(seek_);
    auto* transportRow = new QHBoxLayout;
    playbackTime_ = new QLabel(transport_);
    playbackTime_->setObjectName(QStringLiteral("castSecondary"));
    transportRow->addWidget(playbackTime_, 1);
    playPause_ = new QPushButton(tr("Pause"), transport_);
    transportRow->addWidget(playPause_);
    transportLayout->addLayout(transportRow);
    castLayout->addWidget(transport_);
    layout->addWidget(receiverPanel_);

    auto* appleCard = new QFrame(this);
    appleCard->setObjectName(QStringLiteral("castCard"));
    applePanel_ = appleCard;
    auto* appleLayout = new QVBoxLayout(appleCard);
    appleLayout->setContentsMargins(14, 14, 14, 14);
    auto* appleHelp = new QLabel(tr("In VLC on Apple TV, enable Remote Playback. Enter the address shown on the TV."), appleCard);
    appleHelp->setWordWrap(true);
    appleAddress_ = new QLineEdit(QSettings().value(QStringLiteral("cast/appleTvVlcAddress")).toString(), appleCard);
    appleAddress_->setAccessibleName(tr("VLC Remote Playback address"));
    appleAddress_->setPlaceholderText(QStringLiteral("http://192.168.1.10:8080"));
    appleLayout->addWidget(appleHelp);
    appleLayout->addWidget(appleAddress_);
    layout->addWidget(applePanel_);

    auto* ipadCard = new QFrame(this);
    ipadCard->setObjectName(QStringLiteral("castCard"));
    ipadPanel_ = ipadCard;
    auto* ipadLayout = new QVBoxLayout(ipadPanel_);
    ipadLayout->setContentsMargins(14, 14, 14, 14);
    auto* instruction = new QLabel(tr("Open the link or scan the QR code on your iPad. In Safari, play the video, tap AirPlay and select Apple TV."), ipadPanel_);
    instruction->setWordWrap(true);
    ipadLayout->addWidget(instruction);

    linkPanel_ = new QWidget(ipadPanel_);
    auto* linkLayout = new QHBoxLayout(linkPanel_);
    linkLayout->setContentsMargins(0, 0, 0, 0);
    qr_ = new QLabel(linkPanel_);
    qr_->setObjectName(QStringLiteral("castQrCode"));
    qr_->setAccessibleName(tr("Scan the playback link on iPad"));
    linkLayout->addWidget(qr_, 0, Qt::AlignVCenter);
    auto* linkFields = new QVBoxLayout;
    page_ = new QLineEdit(linkPanel_);
    page_->setObjectName(QStringLiteral("castPlaybackLink"));
    page_->setReadOnly(true);
    page_->setAccessibleName(tr("iPad playback link"));
    copy_ = new QPushButton(tr("Copy link"), linkPanel_);
    linkFields->addWidget(page_);
    linkFields->addWidget(copy_, 0, Qt::AlignLeft);
    linkLayout->addLayout(linkFields, 1);
    ipadLayout->addWidget(linkPanel_);
    layout->addWidget(ipadPanel_);

    options_ = new QPushButton(tr("Sharing settings"), this);
    options_->setCheckable(true);
    layout->addWidget(options_, 0, Qt::AlignLeft);
    auto* settings = new QWidget(this);
    auto* form = new QFormLayout(settings);
    form->setContentsMargins(0, 0, 0, 0);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    interfaces_ = new QComboBox(settings);
    interfaces_->setObjectName(QStringLiteral("castNetwork"));
    for (const auto& interface : QNetworkInterface::allInterfaces()) {
        if (!interface.flags().testFlag(QNetworkInterface::IsUp) ||
            !interface.flags().testFlag(QNetworkInterface::IsRunning)) continue;
        for (const auto& entry : interface.addressEntries()) {
            const auto address = entry.ip();
            if (eligibleLanAddress(address) && interfaces_->findData(address.toString()) < 0)
                interfaces_->addItem(tr("%1 · %2").arg(interface.humanReadableName(), address.toString()),
                                     address.toString());
        }
    }
    form->addRow(tr("Local network"), interfaces_);
    mode_ = new QComboBox(settings);
    mode_->setObjectName(QStringLiteral("castVideoMode"));
    if (!localMp4(source_.url).isEmpty())
        mode_->addItem(tr("Original MP4"), int(VideoMode::OriginalMp4));
    mode_->addItem(tr("Compatible video · H.264 / AAC"), int(VideoMode::Compatible));
    if (!source_.hdr && supportsProgressiveProcessing(source_.animeJanai))
        mode_->addItem(tr("Apply AnimeJaNai / RIFE · progressive video"), int(VideoMode::AnimeJanai));
    form->addRow(tr("Video"), mode_);
    settings->hide();
    layout->addWidget(settings);
    connect(options_, &QPushButton::toggled, this, [this, settings](bool expanded) {
        settings->setVisible(expanded);
        resize(width(), sizeHint().height());
    });

    status_ = new QLabel(interfaces_->count() ? QString()
                                             : tr("No active private IPv4 network was found."), this);
    status_->setTextFormat(Qt::PlainText);
    status_->setObjectName(QStringLiteral("castSecondary"));
    status_->setWordWrap(true);
    layout->addWidget(status_);
    progress_ = new QProgressBar(this);
    progress_->setAccessibleName(tr("Video preparation"));
    layout->addWidget(progress_);

    auto* actions = new QHBoxLayout;
    auto* close = new QPushButton(tr("Close"), this);
    stop_ = new QPushButton(tr("Stop sharing"), this);
    stop_->setObjectName(QStringLiteral("castStop"));
    prepare_ = new QPushButton(tr("Play on TV"), this);
    prepare_->setObjectName(QStringLiteral("castPrimary"));
    prepare_->setDefault(true);
    actions->addWidget(close);
    actions->addStretch();
    actions->addWidget(stop_);
    actions->addWidget(prepare_);
    layout->addLayout(actions);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
}

void CastDialog::applyAppearance() {
    const QPalette colors = QApplication::palette();
    const QString accent = shell::accent().name();
    const QString base = colors.color(QPalette::Base).name();
    const QString text = colors.color(QPalette::WindowText).name();
    const QString muted = colors.color(QPalette::PlaceholderText).name();
    const QString border = colors.color(QPalette::Mid).name();
    const QString ink = colors.color(QPalette::HighlightedText).name();
    const bool dark = colors.color(QPalette::Window).lightness() < 128;
    const QString error = (dark ? shell::red().lighter(152) : shell::red().darker(165)).name();
    const QString radius = QString::number(std::clamp(shell::cornerRadius(), 7.0, 15.0), 'f', 0);
    setStyleSheet(QStringLiteral(
        "QLabel#castTitle { color: %5; font-size: 20px; font-weight: 700; background: transparent; }"
        "QFrame#castCard { background: %1; border: 1px solid %2; border-radius: %3px; }"
        "QLabel#castSecondary { color: %4; background: transparent; }"
        "QLabel#castError { color: %8; background: transparent; }"
        "QPushButton#castTab { padding: 9px 14px; border: 1px solid %2;"
            "border-radius: %3px; background: %1; color: %4; }"
        "QPushButton#castTab:checked { border-color: %6; color: %5; font-weight: 600; }"
        "QPushButton#castTab:focus { border-color: %6; }"
        "QPushButton#castPrimary:enabled { color: %7; background: %6; border: 1px solid %6;"
            "border-radius: %3px; padding: 9px 19px; font-weight: 600; }"
        "QPushButton#castPrimary:enabled:hover { border-color: %5; }"
        "QProgressBar { border: 1px solid %2; border-radius: 7px; text-align: center; min-height: 15px; }"
        "QProgressBar::chunk { background: %6; border-radius: 5px; }"
    ).arg(base, border, radius, muted, text, accent, ink, error));
}

CastDialog::~CastDialog() {
    closing_ = true;
    qrProcess_.disconnect(this);
    if (preparation_) preparation_->cancelled.store(true);
    stopSender();
    lan_.stop();
    if (qrProcess_.state() != QProcess::NotRunning) {
        qrProcess_.kill();
        qrProcess_.waitForFinished(350);
    }
    setup_.disconnect(this);
    if (setup_.state() != QProcess::NotRunning) {
        setup_.kill();
        setup_.waitForFinished(750);
    }
    if (setup_.state() == QProcess::NotRunning && !partialEnvironment_.isEmpty())
        QDir(partialEnvironment_).removeRecursively();
}

void CastDialog::cancelPendingPreparations() {
    for (const auto& cancel : preparationJobs()) cancel();
}

bool CastDialog::hasPendingPreparations() {
    return !preparationJobs().isEmpty();
}

void CastDialog::loadReceiver() {
    if (lan_.mediaUrl().isEmpty() || devices_->currentIndex() < 0) return;
    loading_ = true;
    castStatus_->setText(tr("Opening the video on the receiver…"));
    send({{QStringLiteral("action"), QStringLiteral("load")},
          {QStringLiteral("device"), devices_->currentData().toString()},
          {QStringLiteral("url"), lan_.mediaUrl().toString()},
          {QStringLiteral("title"), source_.title.left(200)},
          {QStringLiteral("position"), lan_.isStreaming() ? 0.0 : source_.position},
          {QStringLiteral("streaming"), lan_.isStreaming()}});
    updateControls();
}

void CastDialog::loadAppleTv() {
    const auto url = vlcAddress(appleAddress_->text());
    if (url.isEmpty() || lan_.mediaUrl().isEmpty()) return;
    QSettings().setValue(QStringLiteral("cast/appleTvVlcAddress"), url.toString());
    preparationFailed_ = false;
#ifdef MIKAI_CAST_VLC_WEBSOCKETS
    loading_ = true;
    status_->setText(tr("Opening the video in VLC on Apple TV…"));
    vlc_->play(url, lan_.mediaUrl(), lan_.isStreaming() ? 0.0 : source_.position);
#else
    // VLC's own interface can receive the URL from the PC's browser.
    QApplication::clipboard()->setText(lan_.mediaUrl().toString());
    QDesktopServices::openUrl(url);
    status_->setText(tr("Stream link copied. Paste it into Open URL on the VLC page."));
#endif
    updateControls();
}

void CastDialog::startShare() {
    const int destination = destinations_->checkedId();
    const bool television = destination == kChromecast;
    if (interfaces_->currentIndex() < 0 ||
        (television && (!senderReady_ || devices_->currentIndex() < 0)) ||
        (destination == kAppleTv && vlcAddress(appleAddress_->text()).isEmpty())) return;
    if (preparation_ && (lan_.mediaUrl().isEmpty() || preparation_->cancelled.load())) return;
    const auto position = currentPosition_ ? currentPosition_() : std::optional<double>(source_.position);
    if (!position.has_value() || !std::isfinite(*position)) {
        status_->setText(tr("The video changed. Open the share dialog again."));
        return;
    }
    const double clampedPosition = std::clamp(*position, 0.0, std::max(0.0, source_.duration - 0.1));
    const auto selectedMode = VideoMode(mode_->currentData().toInt());
    const QString selectedInterface = interfaces_->currentData().toString();
    int selectedAudioTrack = source_.audioTrackIndex;
    if (currentAudioTrack_) {
        if (const auto liveAudio = currentAudioTrack_(); liveAudio.has_value()) {
            selectedAudioTrack = *liveAudio;
        }
    }
    if (selectedMode == VideoMode::Compatible && selectedAudioTrack == -3) {
        status_->setText(tr("External audio sidecars cannot be forwarded in Compatible sharing; select an embedded audio track or Audio Off."));
        preparationFailed_ = true;
        updateControls();
        return;
    }
    if (!lan_.mediaUrl().isEmpty()) {
        const bool needReprepare = loadFailed_ && (
            selectedMode != preparedMode_ ||
            selectedInterface != preparedInterface_ ||
            (lan_.isStreaming() && std::abs(clampedPosition - source_.position) > 1.0) ||
            (lan_.isStreaming() && selectedAudioTrack != preparedAudioTrack_));
        if (!needReprepare) {
            if (television) loadReceiver();
            if (destination == kAppleTv) loadAppleTv();
            return;
        }
        stopShare();
    }
    source_.position = clampedPosition;
    source_.audioTrackIndex = selectedAudioTrack;
    preparedMode_ = selectedMode;
    preparedInterface_ = selectedInterface;
    preparedAudioTrack_ = selectedAudioTrack;
    preparationFailed_ = false;
    auto request = std::make_shared<Preparation>();
    request->files = std::make_shared<QTemporaryDir>();
    if (!request->files->isValid()) {
        status_->setText(tr("A temporary media directory could not be created."));
        preparationFailed_ = true;
        updateControls();
        return;
    }
    const auto mode = VideoMode(mode_->currentData().toInt());
    request->address = QHostAddress(interfaces_->currentData().toString());
    request->destination = destination;
    request->streaming = mode == VideoMode::Compatible || mode == VideoMode::AnimeJanai;
    preparation_ = request;
    status_->setText(request->streaming ? tr("Buffering the first few seconds…") : tr("Preparing to share…"));
    progress_->setRange(0, 0);
    auto* worker = QThread::create([request, source = source_, mode] {
        request->result = prepareMedia(source, mode, request->files->path(),
            request->cancelled, [request](PreparationPhase phase, int percent) {
                request->percent.store(percent);
                request->phase.store(phase);
            });
    });
    // Closing the dialog never blocks on FFmpeg/GPU work. The application owns
    // the thread as a final fallback, and its normal quit gate drains this list
    // while queued completions can still run on the GUI thread.
    worker->setParent(QCoreApplication::instance());
    preparationJobs().insert(worker, [request] { request->cancelled.store(true); });
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, worker,
            [request] { request->cancelled.store(true); });
    connect(worker, &QThread::finished, QCoreApplication::instance(), [worker] {
        preparationJobs().remove(worker);
    });
    connect(worker, &QThread::finished, this, [this, request] {
        if (request != preparation_) return;
        if (!request->cancelled.load()) {
            if (request->result.path.isEmpty()) {
                if (!lan_.mediaUrl().isEmpty()) stopShare();
                preparationFailed_ = true;
                status_->setText(request->result.error);
            } else if (lan_.mediaUrl().isEmpty()) {
                publishMedia(request->result.path);
            }
        }
        preparation_.reset();
        updateControls();
        resize(width(), sizeHint().height());
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
    updateControls();
}

void CastDialog::publishMedia(const QString& path) {
    QString error;
    if (!lan_.start(preparation_->address, path, &error, source_.title)) {
        preparation_->cancelled.store(true);
        preparationFailed_ = true;
        status_->setText(error);
    } else {
        currentFiles_ = preparation_->files;
        page_->setText(lan_.pageUrl(lan_.isStreaming() ? 0.0 : source_.position).toString());
        const int destination = preparation_->destination;
        status_->setText(destination == kIpad ? tr("Link ready. Open it on your iPad.") : QString());
        if (destination == kChromecast) loadReceiver();
        else if (destination == kAppleTv) loadAppleTv();
        else updateQr(page_->text());
    }
    updateControls();
    resize(width(), sizeHint().height());
}

void CastDialog::updateQr(const QString& url) {
    const auto program = QStandardPaths::findExecutable(QStringLiteral("qrencode"));
    if (closing_ || url.isEmpty() || program.isEmpty() || qrProcess_.state() != QProcess::NotRunning) return;
    qrUrl_ = url;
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
    const bool restartDiscovery = loading_ && destinations_->checkedId() == kChromecast;
    if (restartDiscovery) stopSender();
    else if (casting_) send({{QStringLiteral("action"), QStringLiteral("stop")}});
#ifdef MIKAI_CAST_VLC_WEBSOCKETS
    vlc_->disconnectReceiver();
#endif
    loading_ = false;
    applePlaying_ = false;
    casting_ = false;
    playing_ = false;
    preparationFailed_ = false;
    loadFailed_ = false;
    lan_.stop();
    currentFiles_.reset();
    page_->clear();
    qrUrl_.clear();
    if (qrProcess_.state() != QProcess::NotRunning) qrProcess_.kill();
    qr_->clear();
    status_->setText(tr("Sharing stopped."));
    updateControls();
    resize(width(), sizeHint().height());
    if (restartDiscovery) scan();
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
    auto setupEnvironment = mikai::backend::hostToolEnvironment();
    // Cancelled pip work must leave its temporary files in the same owned tree.
    for (const auto* name : {"TMPDIR", "TMP", "TEMP"})
        setupEnvironment.insert(QString::fromLatin1(name), partialEnvironment_);
    // pip's isolated mode still reads system configuration. Disable that too:
    // its default no-input keyring provider must not launch an external helper.
#ifdef Q_OS_WIN
    setupEnvironment.insert(QStringLiteral("PIP_CONFIG_FILE"), QStringLiteral("nul"));
#else
    setupEnvironment.insert(QStringLiteral("PIP_CONFIG_FILE"), QProcess::nullDevice());
#endif
    setup_.setProcessEnvironment(setupEnvironment);
    // Even wheel-only pip may probe Linux distribution metadata through an
    // external command. Optional probes handle OSError and use their fallback;
    // anything requiring a child process must fail this supervised bootstrap.
    const QString noChildProcesses = QStringLiteral(
        "import sys\n"
        "def _mikai_no_children(event, arguments):\n"
        "    if event in ('subprocess.Popen', 'os.posix_spawn', 'os.system', "
            "'os.fork', 'os.forkpty', 'os.exec', 'os.spawn', '_winapi.CreateProcess'):\n"
        "        raise OSError('Chromecast setup requires wheels without external processes')\n"
        "sys.addaudithook(_mikai_no_children)\n");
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
    connect(&setup_, &QProcess::finished, this, [this, finish, program, noChildProcesses, creating = true](int rc, QProcess::ExitStatus state) mutable {
        if (rc != 0 || state != QProcess::NormalExit) { finish(false); return; }
        if (!creating) { finish(true); return; }
        creating = false;
        QFile location(QDir(partialEnvironment_).filePath(QStringLiteral("mikai-purelib")));
        if (!location.open(QIODevice::ReadOnly) || location.size() > 16384) { finish(false); return; }
        const QFileInfo purelib(QString::fromUtf8(location.readAll()));
        location.close();
        location.remove();
        const auto target = purelib.canonicalFilePath();
        const auto owned = QFileInfo(partialEnvironment_).canonicalFilePath();
        const auto relative = QDir(owned).relativeFilePath(target);
        if (target.isEmpty() || owned.isEmpty() || !purelib.isDir() || relative == QLatin1String(".") ||
            relative == QLatin1String("..") || relative.startsWith(QLatin1String("../")) ||
            QDir::isAbsolutePath(relative)) { finish(false); return; }
        // The base interpreter installs wheels directly into the owned venv.
        // No ensurepip, source build, bytecode compilation or venv redirector
        // can spawn a Python descendant that outlives this supervised process.
        const auto pip = noChildProcesses + QStringLiteral(
            "import runpy\n"
            "sys.argv = ['pip'] + sys.argv[1:]\n"
            "runpy.run_module('pip', run_name='__main__')\n");
        setup_.start(program, {
            QStringLiteral("-I"), QStringLiteral("-c"), pip,
            QStringLiteral("--isolated"), QStringLiteral("install"), QStringLiteral("--no-input"),
            QStringLiteral("--disable-pip-version-check"), QStringLiteral("--only-binary=:all:"),
            QStringLiteral("--no-compile"), QStringLiteral("--target"), target,
            QStringLiteral("--index-url"), QStringLiteral("https://pypi.org/simple"),
            QStringLiteral("PyChromecast==14.1.1")});
    });
    QTimer::singleShot(180000, &setup_, [this, current = partialEnvironment_] {
        if (partialEnvironment_ == current && setup_.state() != QProcess::NotRunning) setup_.kill();
    });
    castStatus_->setText(tr("Setting up Chromecast support…"));
    // Python 3.11+ supplies the platform's venv scheme without executing the
    // environment's interpreter (a redirector executable on Windows).
    const QString bootstrap = noChildProcesses + QStringLiteral(
        "import pathlib, sys, sysconfig, venv\n"
        "if sys.version_info < (3, 11): raise RuntimeError('Python 3.11 or newer is required')\n"
        "root = pathlib.Path(sys.argv[1]).resolve()\n"
        "venv.EnvBuilder(with_pip=False).create(str(root))\n"
        "purelib = pathlib.Path(sysconfig.get_path('purelib', scheme='venv', "
            "vars={'base': str(root), 'platbase': str(root)})).resolve()\n"
        "purelib.relative_to(root)\n"
        "(root / 'mikai-purelib').write_text(str(purelib), encoding='utf-8')\n");
    setup_.start(program, {QStringLiteral("-I"), QStringLiteral("-c"), bootstrap, partialEnvironment_});
    updateControls();
}

void CastDialog::scan() {
    if (senderReady_) {
        send({{QStringLiteral("action"), QStringLiteral("devices")}});
        return;
    }
    if (sender_) return;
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
    updateControls();
    senderBuffer_.clear();
    sender_ = new QProcess(this);
    sender_->setProcessEnvironment(mikai::backend::hostToolEnvironment());
    sender_->setStandardErrorFile(QProcess::nullDevice());
    connect(sender_, &QProcess::readyReadStandardOutput, this, &CastDialog::readSender);
    connect(sender_, &QProcess::finished, this, [this] {
        stopSender();
        castStatus_->setText(tr("Chromecast discovery ended. Find devices again to reconnect."));
        updateControls();
    });
    connect(sender_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        stopSender();
        castStatus_->setText(tr("The Chromecast sender could not be started."));
        updateControls();
    });
    sender_->start(python(), {QStringLiteral("-I"), QStringLiteral("-u"), QStringLiteral("-c"),
                              QString::fromUtf8(script.readAll()), interfaces_->currentData().toString()});
}

void CastDialog::send(const QJsonObject& command) {
    if (!sender_ || sender_->state() != QProcess::Running || sender_->bytesToWrite() > 16384) return;
    sender_->write(QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n');
}

void CastDialog::readSender() {
    if (!sender_) return;
    senderBuffer_ += sender_->readAllStandardOutput();
    if (senderBuffer_.size() > 256 * 1024) { sender_->kill(); return; }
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
        const auto available = event.value(QStringLiteral("devices")).toArray();
        if (available == knownDevices_) {
            const auto empty = tr("No Chromecast receivers found yet.");
            if (available.isEmpty() && castStatus_->text() != empty) {
                castStatus_->setText(empty);
                updateControls();
            }
            return;
        }
        knownDevices_ = available;
        // Never redirect the selected Chromecast while the receiver picker is
        // disabled during an active connect or playback session (#605).
        if (!devices_->isEnabled() || casting_ || loading_) {
            return;
        }
        const QString remembered = rememberedDeviceId_.isEmpty()
            ? devices_->currentData().toString() : rememberedDeviceId_;
        devices_->blockSignals(true);
        devices_->clear();
        for (const auto& value : available) {
            const auto device = value.toObject();
            devices_->addItem(device.value(QStringLiteral("name")).toString().left(120),
                              device.value(QStringLiteral("id")).toString());
        }
        int index = devices_->findData(remembered);
        devices_->setCurrentIndex(index >= 0 ? index : available.size() == 1 ? 0 : -1);
        devices_->blockSignals(false);
        if (!casting_ && !loading_)
            castStatus_->setText(devices_->count() ? QString() : tr("No Chromecast receivers found yet."));
    } else if (kind == QLatin1String("buffering")) {
        if (loading_) castStatus_->setText(tr("Buffering on Chromecast…"));
    } else if (kind == QLatin1String("status") || kind == QLatin1String("loaded")) {
        const bool wasCasting = casting_;
        casting_ = !lan_.mediaUrl().isEmpty() && event.value(QStringLiteral("active")).toBool();
        const auto state = event.value(QStringLiteral("state")).toString();
        playing_ = state == QLatin1String("PLAYING") || state == QLatin1String("BUFFERING");
        const double duration = event.value(QStringLiteral("duration")).toDouble();
        seek_->setProperty("duration", duration);
        if (duration > 0 && !seek_->isSliderDown()) {
            const double position = event.value(QStringLiteral("position")).toDouble();
            playbackTime_->setText(tr("%1 / %2").arg(playbackTime(position), playbackTime(duration)));
            const QSignalBlocker block(seek_);
            seek_->setValue(int(std::clamp(position / duration, 0.0, 1.0) * seek_->maximum()));
        }
        if (kind == QLatin1String("loaded")) {
            loading_ = false;
            loadFailed_ = false;
            if (casting_) emit receiverStarted();
        }
        if (casting_ && state == QLatin1String("BUFFERING"))
            castStatus_->setText(tr("Buffering on Chromecast…"));
        else if (casting_ || wasCasting || kind == QLatin1String("loaded"))
            castStatus_->setText(casting_ ? (playing_ ? tr("Playing on Chromecast.")
                                                 : tr("Chromecast paused."))
                                     : tr("Chromecast playback ended."));
    } else if (kind == QLatin1String("error")) {
        loading_ = false;
        if (!casting_) loadFailed_ = true;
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
    if (auto* retiring = sender_) {
        send({{QStringLiteral("action"), QStringLiteral("quit")}});
        retiring->closeWriteChannel();
        sender_ = nullptr;
        retiring->disconnect(this);
        if (retiring->state() == QProcess::NotRunning) {
            retiring->deleteLater();
        } else {
            // Allow the helper to retire its owned media after the dialog
            // closes. A deadline reaps only the helper owned by this dialog.
            retiring->setParent(QCoreApplication::instance());
            connect(retiring, &QProcess::finished, retiring, &QObject::deleteLater);
            connect(retiring, &QProcess::errorOccurred, retiring, [retiring](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) retiring->deleteLater();
            });
            QTimer::singleShot(650, retiring, [retiring] {
                if (retiring->state() != QProcess::NotRunning) retiring->kill();
            });
        }
    }
    senderReady_ = false;
    casting_ = false;
    loading_ = false;
    knownDevices_ = {};
    devices_->clear();
}

void CastDialog::updateControls() {
    const int destination = destinations_->checkedId();
    const bool television = destination == kChromecast;
    const bool apple = destination == kAppleTv;
    const bool ready = !lan_.mediaUrl().isEmpty();
    const bool preparing = preparation_ && !ready;
    const bool busy = preparing || loading_ || casting_ || applePlaying_;
    const bool haveSender = !python().isEmpty();

    receiverPanel_->setVisible(television);
    ipadPanel_->setVisible(destination == kIpad);
    applePanel_->setVisible(apple);
    appleAddress_->setEnabled(!busy);
    linkPanel_->setVisible(destination == kIpad && ready);
    qr_->setVisible(ready && !qr_->pixmap().isNull());
    transport_->setVisible(television && casting_);
    for (auto* tab : destinations_->buttons()) tab->setEnabled(!busy);

    const bool unlockForRetry = ready && loadFailed_;
    mode_->setEnabled(!busy && (!ready || unlockForRetry));
    interfaces_->setEnabled(!busy && (!ready || unlockForRetry));
    options_->setEnabled(!busy && (!ready || unlockForRetry));
    devices_->setVisible(haveSender);
    devices_->setEnabled(!busy && devices_->count());
    scan_->setVisible(haveSender && !casting_);
    scan_->setEnabled(interfaces_->count() && !settingUp_ && !busy);
    installSupport_->setVisible(!haveSender);
    installSupport_->setEnabled(!settingUp_ && !busy);
    castStatus_->setVisible(television && !castStatus_->text().isEmpty());
    playPause_->setEnabled(casting_ && !loading_);
    playPause_->setText(playing_ ? tr("Pause") : tr("Resume"));
    seek_->setEnabled(casting_ && !loading_ && seek_->property("duration").toDouble() > 0);
    copy_->setEnabled(ready);

    QString action = television ? tr("Play on TV") : tr("Create iPad link");
    if (apple) {
#ifdef MIKAI_CAST_VLC_WEBSOCKETS
        action = tr("Play on Apple TV");
#else
        action = tr("Open VLC on PC");
#endif
    }
    prepare_->setText(preparationFailed_ ? tr("Try again") : action);
    prepare_->setMinimumWidth(prepare_->fontMetrics().horizontalAdvance(prepare_->text()) + 44);
    prepare_->setVisible(!casting_ && !applePlaying_ && (destination != kIpad || !ready));
    const bool destinationReady = television ? senderReady_ && devices_->currentIndex() >= 0
                                  : apple ? !vlcAddress(appleAddress_->text()).isEmpty() : !ready;
    prepare_->setEnabled(!busy && interfaces_->count() && destinationReady);
    stop_->setText(preparing || loading_ ? tr("Cancel") : tr("Stop sharing"));
    stop_->setVisible(ready || preparing || loading_);
    stop_->setEnabled(!preparing || !preparation_->cancelled.load());
    progress_->setVisible(preparing && !preparation_->cancelled.load());
    status_->setVisible(!status_->text().isEmpty());
    const QString statusRole = preparationFailed_ ? QStringLiteral("castError") : QStringLiteral("castSecondary");
    if (status_->objectName() != statusRole) {
        status_->setObjectName(statusRole);
        status_->style()->unpolish(status_);
        status_->style()->polish(status_);
    }
}

} // namespace mplayer::cast

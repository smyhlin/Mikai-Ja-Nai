#include "pages/MainWindow.hpp"
#include "pages/CompanionSession.hpp"
#include "gui/VideoDropTarget.hpp"

#include "dialogs/SettingsDialog.hpp"
#include "dialogs/ComponentStoreTab.hpp"
#include "pages/SearchPage.hpp"
#include "pages/TitlePage.hpp"
#include "state/NativeComponentProvisioner.hpp"

#include <native/components/NativeComponentCatalog.hpp>
#include <native/components/AnimeJanaiRuntimeStore.hpp>
#include <native/components/NativeGpuProbe.hpp>
#include "state/NativePlaybackAssembly.hpp"
#include "state/QualityCache.hpp"
#include "state/SettingsKeys.hpp"
#include "support/PlaybackLink.hpp"
#include "theme/Metrics.hpp"
#include "theme/Theme.hpp"
#include "workers/Runner.hpp"

#include <backend/MikaiClient.hpp>
#include <backend/Streams.hpp>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUuid>
#include <cmath>
#include <limits>
#include <backend/UpdateCheck.hpp>
#include <native/prepare/NativePreparationContext.hpp>
#include <native/bundle/NativeRuntimeSelection.hpp>

#include <player/quick/PlayerController.hpp>
#include <player/core/VideoSession.hpp>
#include <player/quick/PlayerWindow.hpp>
#include <QAbstractButton>
#include <memory>
#include <optional>
#include <QtCore/QDebug>
#include <QtCore/QDateTime>
#include <QtCore/QElapsedTimer>
#include <QtCore/QMetaObject>
#include <QtCore/QTimer>
#include <QtCore/QVector>
#include <native/prepare/NativeFrameFixture.hpp>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QUrl>
#include <QVariant>
#include <QApplication>
#include <QCheckBox>
#include <QDesktopServices>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QKeyEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFont>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QToolButton>
#include <QSizePolicy>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWindow>

namespace mikai::app {

namespace {

/// The player that currently owns playback: the one on the page on screen when it
/// has an active source, otherwise the standalone media player. PiP keeps that
/// controller alive while its native window changes presentation, so liveness
/// comes from `hasActiveSource()`, never visibility or child order.
mplayer::quick::PlayerController* owningPlaybackPlayer(
    QWidget* page, mplayer::quick::PlayerController* local) {
    if (page != nullptr) {
        mplayer::quick::PlayerController* found = nullptr;
        const QList<mplayer::quick::PlayerController*> players =
            page->findChildren<mplayer::quick::PlayerController*>();
        for (mplayer::quick::PlayerController* candidate : players) {
            if (candidate != nullptr && candidate->hasActiveSource()) {
                found = candidate;
            }
        }
        if (found != nullptr) return found;
    }
    return local != nullptr && local->hasActiveSource() ? local : nullptr;
}

/// One settings dialog's live preparation job. The owning core, the job
/// generation and the capture's position provenance all move while the settings
/// dialog is open, so they live in one shared value rather than in a captured
/// pointer or a widget's label.
struct SettingsNativeJob {
    QPointer<mplayer::quick::PlayerController> core;
    quint64 generation = 0;
    int frameIndex = -1;
    QElapsedTimer deadline;
    QVector<QMetaObject::Connection> frameConnections;
    quint64 lastPositionEpoch = 0;
    double lastPosition = -1.0;
    bool havePosition = false;
};

/// How long an explicit Prepare click waits for the owning core to report the
/// source and device its probe observed. A deadline, not a retry: the refusal is
/// named and nothing is guessed.
constexpr int kNativeContextWaitMs = 8000;

/// Gives an ask the window it belongs to as its native owner without making it
/// that window's QObject child: the frame running the ask's `exec()` loop owns
/// and deletes it, so a player deleted from the shell's own close and
/// navigation paths cannot take a dialog whose loop is still running. Stacking
/// and placement only need the native relation.
void attachPromptOwner(QDialog* prompt, QWidget* shell, bool preferActiveWindow,
                       QWindow* preferredWindow = nullptr) {
    QWidget* owner = preferActiveWindow ? QApplication::activeWindow() : nullptr;
    if (owner == shell) owner = nullptr;
    if (owner != nullptr &&
        (owner->windowType() == Qt::Popup || owner->windowType() == Qt::ToolTip)) {
        // A menu or tooltip is about to close: naming it would leave the ask
        // owned by a window that vanishes as soon as the pointer moves.
        owner = nullptr;
    }
    // The owner must be named before the window is shown: the platform applies
    // the transient relation while showing it, which is what keeps the ask
    // above a fullscreen player and off the taskbar.
    prompt->winId();
    QWidget* nativeOwner = owner != nullptr ? owner : shell;
    QWindow* transientParent = preferredWindow;
    if (transientParent == nullptr && nativeOwner != nullptr) {
        transientParent = nativeOwner->windowHandle();
    }
    if (transientParent != nullptr) {
        prompt->windowHandle()->setTransientParent(transientParent);
    }
    // Centre on the player's screen when it owns playback, otherwise the
    // active window's screen, so a fullscreen player on another display keeps
    // its modal decision in view.
    QScreen* placement = preferredWindow != nullptr
                             ? preferredWindow->screen()
                             : (owner != nullptr ? owner->screen()
                                                 : (shell != nullptr ? shell->screen() : nullptr));
    if (placement != nullptr) {
        prompt->adjustSize();
        const QRect available = placement->availableGeometry();
        prompt->move(available.center() - QPoint(prompt->width() / 2, prompt->height() / 2));
    }
}

}  // namespace

MainWindow::MainWindow(backend::MikaiClient& client, StartupMode startupMode, QWidget* parent)
    : QWidget(parent), client_(client),
      automaticSetupAllowed_(startupMode == StartupMode::Application) {
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(tr("Mikai Ja Nai"));
    QSize minSize(860, 620);
    QSize defaultSize(1080, 760);
    if (const QScreen* primary = QGuiApplication::primaryScreen()) {
        const QSize available = primary->availableGeometry().size();
        minSize = minSize.boundedTo(available);
        defaultSize = defaultSize.boundedTo(available);
    }
    setMinimumSize(minSize);
    resize(defaultSize);
    {
        const QByteArray savedGeometry =
            QSettings().value(QStringLiteral("window/mainGeometry")).toByteArray();
        if (!savedGeometry.isEmpty()) {
            restoreGeometry(savedGeometry);
        }
    }
    videoDrop_ = new gui::VideoDropTarget(this, gui::VideoDropTarget::OverlayMode::Widget);
    connect(videoDrop_, &gui::VideoDropTarget::videoDropped, this,
            [this](const QString& path) { openMedia(path); });

    runner_ = new Runner(this);
    componentProvisioner_ = new NativeComponentProvisioner(*runner_, this);
    // Owned for the process, not for one Settings dialog. The dialog borrows
    // it and hands it back on close, so Cancel/X there does not stop a download.
    componentsTab_ = new ComponentStoreTab(this);
    componentsTab_->hide();
    // The runner is bound last: binding it is what starts the tab's first
    // inventory scan, and any later setter bumps the run generation, which
    // cancels that scan without a replacement.
    componentsTab_->setClient(&client_);
    componentsTab_->setComponentProvisioner(componentProvisioner_);
    componentsTab_->setRunner(runner_);
    connect(componentsTab_, &ComponentStoreTab::inventoryUpdated, this, [this] {
        if (nativeMaintenancePending_ ||
            (!automaticSetupAllowed_ && !deferredSetupRequested_) ||
            setupDeclined_ || setupPromptOffered_ ||
            componentsTab_ == nullptr || !componentsTab_->inventoryReady() ||
            componentsTab_->acquisitionRunning() ||
            (!deferredSetupRequested_ && componentsTab_->setupPrompt().isEmpty())) return;
        offerAnimeJanaiSetup();
    });
    connect(componentsTab_, &ComponentStoreTab::acquisitionProgress, this,
            &MainWindow::noteComponentAcquisition);
    connect(componentsTab_, &ComponentStoreTab::acquisitionIdle, this,
            &MainWindow::noteComponentAcquisitionIdle);
    qualityCache_ = new QualityCache(this);
    qualityCache_->load();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    stack_ = new QStackedWidget(this);
    root->addWidget(stack_, 1);

    // The download's own readout. Settings is not where it lives: that dialog
    // is modal for as long as it is open, and a pack transfer has to leave the
    // catalogue clickable.
    acquisitionBar_ = new QWidget(this);
    acquisitionBar_->setObjectName(QStringLiteral("componentAcquisitionBar"));
    acquisitionBar_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    acquisitionBar_->setFixedHeight(44);

    auto* acquisitionLayout = new QVBoxLayout(acquisitionBar_);
    acquisitionLayout->setContentsMargins(0, 0, 0, 0);
    acquisitionLayout->setSpacing(0);

    auto* acquisitionRow = new QWidget(acquisitionBar_);
    auto* rowLayout = new QHBoxLayout(acquisitionRow);
    rowLayout->setContentsMargins(theme::kSpacingMedium, 4, theme::kSpacingMedium, 4);
    rowLayout->setSpacing(theme::kSpacingSmall);

    acquisitionStatus_ = new QLabel(acquisitionRow);
    acquisitionStatus_->setObjectName(QStringLiteral("status"));
    acquisitionStatus_->setWordWrap(true);
    rowLayout->addWidget(acquisitionStatus_, 1, Qt::AlignVCenter);

    acquisitionDetails_ = new QPushButton(tr("Components"), acquisitionRow);
    acquisitionDetails_->setObjectName(QStringLiteral("componentAcquisitionDetails"));
    acquisitionDetails_->setFixedHeight(28);
    theme::applyActionRole(acquisitionDetails_, theme::ActionRole::Secondary);

    acquisitionCancel_ = new QPushButton(tr("Cancel"), acquisitionRow);
    acquisitionCancel_->setObjectName(QStringLiteral("componentAcquisitionCancel"));
    acquisitionCancel_->setFixedHeight(28);
    theme::applyActionRole(acquisitionCancel_, theme::ActionRole::Secondary);

    rowLayout->addWidget(acquisitionDetails_, 0, Qt::AlignVCenter);
    rowLayout->addWidget(acquisitionCancel_, 0, Qt::AlignVCenter);
    acquisitionLayout->addWidget(acquisitionRow, 1);

    // A moving line along the bottom edge: the item count alone can stand still
    // for minutes while bytes are still arriving, which reads as a stuck download.
    acquisitionProgress_ = new QProgressBar(acquisitionBar_);
    acquisitionProgress_->setObjectName(QStringLiteral("componentAcquisitionProgress"));
    acquisitionProgress_->setTextVisible(false);
    acquisitionProgress_->setFixedHeight(3);
    acquisitionProgress_->setRange(0, 0);
    acquisitionLayout->addWidget(acquisitionProgress_, 0);

    acquisitionBar_->hide();
    root->addWidget(acquisitionBar_, 0);
    connect(acquisitionDetails_, &QPushButton::clicked, this,
            &MainWindow::openComponentSettings);
    connect(acquisitionCancel_, &QPushButton::clicked, this, [this] {
        componentsTab_->cancelAcquisition();
        // A failure left on the bar after the download stopped is dismissed
        // here. A download that is still winding down keeps the bar.
        if (!componentsTab_->downloadActive()) acquisitionBar_->hide();
    });

    search_ = new SearchPage(*runner_, client_, stack_);
    connect(search_, &SearchPage::openRequested, this,
            [this](const QString& ref, const QString& poster) { openTitle(ref, poster); });
    connect(search_, &SearchPage::settingsRequested, this, &MainWindow::openSettings);
    connect(search_, &SearchPage::companionRequested, this, &MainWindow::openCompanion);
    connect(search_, &SearchPage::checkForUpdatesRequested, this,
            [this] { checkForUpdates(true); });
    connect(search_, &SearchPage::accessSettingsRequested, this,
            &MainWindow::openAccessSettings);
    connect(search_, &SearchPage::mediaFileRequested, this, &MainWindow::chooseMediaFile);
    connect(search_, &SearchPage::mediaUrlRequested, this, &MainWindow::chooseMediaUrl);
    stack_->addWidget(search_);
    QTimer::singleShot(0, this, [this] {
        QSettings settings;
        if (settings.value(QString::fromLatin1(kUpdateNotificationsEnabled), true).toBool())
            checkForUpdates(false);
    });
}

MainWindow::~MainWindow() {
    destroying_ = true;
    delete companion_;
    updateCheckAlive_->store(false);
    delete videoDrop_;
    videoDrop_ = nullptr;
    // Destruction cannot be refused: the player is closed anyway, with the
    // forced stop named and its own close still run first so the core dies
    // before the widget releases what its filter was holding.
    closeMedia(/*forced=*/true);
    // The forced close already released this window's resolution and dropped the
    // pending flag; the guard makes destruction safe even when the close was
    // refused, so no wait outlives the window that started it.
    runtimeSeq_ += 1;
    runtimePending_ = false;
    releaseRuntimeResolution();
    // QObject deletes children in insertion order. The runner and quality
    // cache were created before the page stack, while TitlePage's destructor
    // still needs both during forced shutdown. Destroy every page (including
    // one awaiting deleteLater) while those dependencies are alive.
    QStackedWidget* pages = stack_;
    stack_ = nullptr;
    title_ = nullptr;
    search_ = nullptr;
    delete pages;
    // The close event covers the ordinary path, but a session that ends any
    // other way (a quit() that never delivers one) would otherwise leave the
    // entries unwritten. flushNow() is a no-op once the cache is clean, so
    // running it twice costs nothing.
    qualityCache_->flushNow();
}

mplayer::quick::PlayerController* MainWindow::currentMediaPlayer() const {
    return mediaPlayer_.data();
}

void MainWindow::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
}

void MainWindow::retranslateUi() {
    setWindowTitle(tr("Mikai Ja Nai"));
    // The bar's actions are this window's own words; its status line is the
    // component catalogue's and keeps being issued by the catalogue.
    if (acquisitionDetails_ != nullptr) acquisitionDetails_->setText(tr("Components"));
    if (acquisitionCancel_ != nullptr) acquisitionCancel_->setText(tr("Cancel"));
    restateEnginePreparation();
    if (search_ != nullptr) {
        if (auto* updates = search_->findChild<QToolButton*>(
                QStringLiteral("checkForUpdatesButton")); updates != nullptr) {
            updates->setText(tr("Check for updates"));
            updates->setToolTip(tr("Check for updates"));
            updates->setAccessibleName(tr("Check for updates"));
        }
    }
}

QString MainWindow::enginePreparationTitle() const {
    return tr("Preparing enhancement");
}

QString MainWindow::enginePreparationSummary(bool ok) const {
    return ok ? tr("The engine is ready.")
              : tr("The build stopped; the Processing tab names the reason.");
}

void MainWindow::restateEnginePreparation() {
    if (enginePreparationCore_.isNull()) return;
    mplayer::quick::PlayerController* core = enginePreparationCore_.data();
    if (!enginePreparationStarted_ || !core->enginePreparationVisible()) {
        // Nothing is on screen any more: the build was dismissed, its dialog
        // closed, or it settled and left on its own.
        enginePreparationStarted_ = false;
        enginePreparationSettled_ = false;
        enginePreparationCore_.clear();
        return;
    }
    // Setters, never begin()/end(): the run's elapsed clock, stage, progress and
    // dismiss timer belong to whatever state it already reached. A settled run
    // shows this summary; a running one shows the title.
    if (enginePreparationSettled_) {
        core->updateEnginePreparationSummary(enginePreparationSummary(enginePreparationOk_));
        return;
    }
    core->retitleEnginePreparation(enginePreparationTitle());
}

void MainWindow::closeEvent(QCloseEvent* event) {
    const auto showDeferredCloseNote = [this](const QString& message) {
        if (acquisitionStatus_ != nullptr && acquisitionBar_ != nullptr) {
            acquisitionStatus_->setText(message);
            acquisitionBar_->show();
        }
    };
    if (mplayer::native::animeJanaiRuntimeRelocationInProgress()) {
        showDeferredCloseNote(tr("Waiting for TensorRT runtime relocation to finish before closing…"));
        event->ignore();
        return;
    }
    // A player that has not acknowledged its own native stop refuses its close,
    // and the shell must not go while a core is still stopping work: the close is
    // ignored and the window stays usable for a retry. The same holds for a
    // reentrant close arriving through the player's own settling pump, which
    // finds the same refusal and returns without recursing.
    if (!settingsDialog_.isNull() || !setupPrompt_.isNull() || !componentPrompt_.isNull()) {
        if (!settingsDialog_.isNull()) {
            settingsDialog_->raise();
            settingsDialog_->activateWindow();
        } else if (!setupPrompt_.isNull()) {
            setupPrompt_->raise();
            setupPrompt_->activateWindow();
        } else if (!componentPrompt_.isNull()) {
            componentPrompt_->raise();
            componentPrompt_->activateWindow();
        }
        event->ignore();
        return;
    }
    if (!closeMedia() || !disposeTitle()) {
        showDeferredCloseNote(tr("Finishing active playback shutdown — try closing again in a moment."));
        event->ignore();
        return;
    }
    // The title page flushes when it shuts down, but a session that only browsed
    // the home page never reaches that path. Persist here so those sessions
    // keep their extracted streams, and use the forced variant so the debounce
    // interval cannot swallow the last write.
    QSettings().setValue(QStringLiteral("window/mainGeometry"), saveGeometry());
    qualityCache_->flushNow();
    delete std::exchange(companion_, nullptr);
    QWidget::closeEvent(event);
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        if (title_ != nullptr && stack_ != nullptr && stack_->currentWidget() == title_) {
            title_->escapePage();
            event->accept();
            return;
        }
        if (search_ != nullptr && stack_ != nullptr && stack_->currentWidget() == search_ &&
            search_->escapeSearch()) {
            event->accept();
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void MainWindow::chooseMediaFile() {
    QSettings settings;
    const QString lastDirKey = QString::fromUtf8(kMediaLastOpenDir);
    const QString lastDir = settings.value(lastDirKey).toString();
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Open video file"), lastDir,
        tr("Videos (*.mkv *.mp4 *.webm *.avi *.mov *.m4v *.ts *.m2ts *.mpeg *.mpg "
           "*.flv *.wmv *.ogv *.vob *.3gp *.m3u8 *.m3u);;"
           "All files (*)"));
    if (!file.isEmpty()) {
        settings.setValue(lastDirKey, QFileInfo(file).absolutePath());
        openMedia(file);
    }
}

void MainWindow::chooseMediaUrl() {
    constexpr int kMaxUrlHistory = 20;
    const QString historyKey = QString::fromUtf8(kMediaOpenUrlHistory);

    QSettings settings;
    QStringList history = settings.value(historyKey).toStringList();
    history.removeAll(QString());

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Open video by URL"));
    dialog.setMinimumWidth(480);

    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    auto* promptLabel = new QLabel(tr("Video or stream URL:"), &dialog);
    layout->addWidget(promptLabel);

    auto* combo = new QComboBox(&dialog);
    combo->setEditable(true);
    combo->setInsertPolicy(QComboBox::NoInsert);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMaxVisibleItems(10);
    combo->addItems(history);
    combo->setCurrentIndex(-1);
    combo->clearEditText();
    if (QLineEdit* edit = combo->lineEdit()) {
        edit->setPlaceholderText(QStringLiteral("https://…"));
        edit->setClearButtonEnabled(true);
    }
    promptLabel->setBuddy(combo);
    layout->addWidget(combo);

    auto* validationLabel = new QLabel(&dialog);
    validationLabel->setProperty("textRole", QStringLiteral("danger"));
    validationLabel->setWordWrap(true);
    validationLabel->hide();
    layout->addWidget(validationLabel);

    auto* footer = new QHBoxLayout();
    auto* clearButton = new QPushButton(tr("Clear history"), &dialog);
    theme::applyActionRole(clearButton, theme::ActionRole::Ghost);
    clearButton->setEnabled(!history.isEmpty());
    footer->addWidget(clearButton);
    footer->addStretch(1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QPushButton* okButton = buttons->button(QDialogButtonBox::Ok);
    if (okButton != nullptr) {
        okButton->setEnabled(false);
        theme::applyActionRole(okButton, theme::ActionRole::Primary);
    }
    if (QPushButton* cancelButton = buttons->button(QDialogButtonBox::Cancel)) {
        theme::applyActionRole(cancelButton, theme::ActionRole::Secondary);
    }
    footer->addWidget(buttons);
    layout->addLayout(footer);

    const auto validateInput = [okButton, validationLabel](const QString& rawText) {
        const QString text = rawText.trimmed();
        if (text.isEmpty()) {
            validationLabel->hide();
            if (okButton != nullptr) okButton->setEnabled(false);
            return;
        }
        bool valid = false;
        if (isPlaybackLinkUrl(text)) {
            QString linkErr;
            valid = parsePlaybackLink(text, &linkErr).has_value();
            if (!valid) {
                validationLabel->setText(linkErr);
                validationLabel->show();
            } else {
                validationLabel->hide();
            }
        } else {
            const QUrl parsed = QUrl::fromUserInput(text);
            valid = parsed.isValid() && !parsed.scheme().isEmpty() && !parsed.host().isEmpty();
            if (!valid) {
                validationLabel->setText(tr("Enter a valid http:// or https:// stream URL."));
                validationLabel->show();
            } else {
                validationLabel->hide();
            }
        }
        if (okButton != nullptr) okButton->setEnabled(valid);
    };
    connect(combo, &QComboBox::editTextChanged, &dialog, validateInput);
    if (const QClipboard* cb = QGuiApplication::clipboard()) {
        const QString clip = cb->text().trimmed();
        if (clip.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
            clip.startsWith(QLatin1String("https://"), Qt::CaseInsensitive) ||
            isPlaybackLinkUrl(clip)) {
            combo->setEditText(clip);
            if (QLineEdit* edit = combo->lineEdit()) edit->selectAll();
            validateInput(clip);
        }
    }
    connect(clearButton, &QPushButton::clicked, &dialog, [&history, combo, clearButton, historyKey] {
        const QString current = combo->currentText();
        history.clear();
        combo->clear();
        combo->setEditText(current);
        clearButton->setEnabled(false);
        QSettings store;
        store.remove(historyKey);
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    combo->setFocus();
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QString source = combo->currentText().trimmed();
    if (source.isEmpty()) {
        return;
    }
    if (openMedia(source)) {
        QString storedUrl;
        if (isPlaybackLinkUrl(source)) {
            if (const auto parsed = parsePlaybackLink(source); parsed.has_value()) {
                storedUrl = formatPlaybackLink(*parsed);
            } else {
                storedUrl = source;
            }
        } else {
            // Strip userinfo and query tokens before persisting stream URL history.
            QUrl sanitized = QUrl::fromUserInput(source);
            sanitized.setUserInfo(QString());
            sanitized.setQuery(QString());
            storedUrl = sanitized.isValid() ? sanitized.toString() : source;
        }
        history.removeAll(storedUrl);
        history.prepend(storedUrl);
        while (history.size() > kMaxUrlHistory) {
            history.removeLast();
        }
        QSettings store;
        store.setValue(historyKey, history);
    }
}

bool MainWindow::openMedia(const QString& source) {
    if (destroying_) return false;
    const auto refuse = [this](const QString& detail) {
        qWarning().noquote() << "mikai: media open refused:" << detail;
        if (automaticSetupAllowed_) {
            QMessageBox prompt(QMessageBox::Warning, tr("Cannot open video"), detail,
                               QMessageBox::Ok, this);
            mplayer::quick::PlayerController* player = owningPlaybackPlayer(
                stack_ != nullptr ? stack_->currentWidget() : nullptr, mediaPlayer_.data());
            attachPromptOwner(&prompt, this, /*preferActiveWindow=*/true,
                              player != nullptr ? player->window() : nullptr);
            prompt.exec();
        }
        return false;
    };
    if (source.isEmpty()) {
        return refuse(tr("Choose a video file or enter a stream URL."));
    }
    if (isPlaybackLinkUrl(source)) {
        QString linkErr;
        const auto parsed = parsePlaybackLink(source, &linkErr);
        if (!parsed.has_value()) {
            return refuse(linkErr);
        }
        return openTitle(parsed->ref, QString(), false, *parsed);
    }

    // add-by-URL treats bare input as web input, which is what a typed
    // "example.com/x.m3u8" needs. A relative path is not web input: the first
    // segment would become a host ("http://videos/clip.mp4"), so an existing
    // path wins over that interpretation.
    const QUrl typed = QUrl::fromUserInput(source, {}, QUrl::AssumeLocalFile);
    const QFileInfo sourceInfo(source);
    if (!source.contains(QLatin1String("://")) && sourceInfo.exists() && !sourceInfo.isFile()) {
        return refuse(tr("The selected path is not a video file."));
    }
    const bool pathExistsOffline = !typed.isLocalFile() && !source.contains(QLatin1String("://")) &&
                                   sourceInfo.isFile();
    const QString sourceSuffix = sourceInfo.suffix().toLower();
    const bool videoPathSuffix =
        sourceSuffix == QLatin1String("mkv") || sourceSuffix == QLatin1String("mp4") ||
        sourceSuffix == QLatin1String("webm") || sourceSuffix == QLatin1String("avi") ||
        sourceSuffix == QLatin1String("mov") || sourceSuffix == QLatin1String("m4v") ||
        sourceSuffix == QLatin1String("ts") || sourceSuffix == QLatin1String("m2ts") ||
        sourceSuffix == QLatin1String("mpeg") || sourceSuffix == QLatin1String("mpg");
    const bool hasPathSeparator =
        source.contains(QLatin1Char('/')) || source.contains(QLatin1Char('\\'));
    const bool looksLikeRelativePath =
        hasPathSeparator && typed.host().indexOf(QLatin1Char('.')) < 0 &&
        typed.host() != QLatin1String("localhost");
    const bool looksLikeVideoFilename = !hasPathSeparator && videoPathSuffix;
    const bool missingPath = !typed.isLocalFile() &&
                             !source.contains(QLatin1String("://")) &&
                             (looksLikeRelativePath || looksLikeVideoFilename);
    if (missingPath && !pathExistsOffline) {
        return refuse(tr("The video file does not exist or cannot be read."));
    }
    const QUrl url = pathExistsOffline
                         ? QUrl::fromLocalFile(sourceInfo.absoluteFilePath())
                         : typed;
    if (!url.isValid()) {
        return refuse(tr("The video path or URL is not valid."));
    }
    if (url.isLocalFile()) {
        const QFileInfo file(url.toLocalFile());
        if (!file.isFile() || !file.isReadable()) {
            return refuse(tr("The video file does not exist or cannot be read."));
        }
    } else {
        const QString scheme = url.scheme().toLower();
        if ((scheme != QLatin1String("http") && scheme != QLatin1String("https")) ||
            url.host().isEmpty()) {
            return refuse(tr("Only local files and HTTP or HTTPS stream URLs are supported."));
        }
    }
    const QString media = url.isLocalFile() ? url.toLocalFile() : url.toString(QUrl::FullyEncoded);
    QString caption = url.fileName();
    if (caption.isEmpty()) {
        caption = url.host().isEmpty() ? tr("Video") : url.host();
    }
    if (!closeMedia()) {
        // The player being replaced is still stopping native work, so replacing
        // it would destroy that stop; the open is refused and the current player
        // stays exactly as it is.
        qWarning().noquote() << "mikai: media open refused (native stop unsettled)";
        return false;
    }
    // closeMedia() deleted the replaced controller synchronously. A deferred
    // deletion would let old end-file events or retry callbacks address the
    // replacement source.
    mediaPlayer_ = new mplayer::quick::PlayerController(caption, media, this);
    connect(mediaPlayer_, &mplayer::quick::PlayerController::runtimeRequested,
            this, &MainWindow::requestMediaRuntime);
    const QPointer<mplayer::quick::PlayerController> openedPlayer = mediaPlayer_;
    connect(openedPlayer.data(),
            &mplayer::quick::PlayerController::processingSettingsRequested,
            this, [this, openedPlayer](mplayer::shell::ProcessingSettingsIntent intent) {
                if (openedPlayer.isNull() || !openedPlayer->hasActiveSource()) return;
                openSettingsForIntent(intent, openedPlayer);
            });
    connect(mediaPlayer_, &mplayer::quick::PlayerController::componentSetupRequested,
            this, &MainWindow::offerAnimeJanaiSetup);
    connect(mediaPlayer_, &mplayer::quick::PlayerController::upscalersRequested,
            this, &MainWindow::openUpscalerSettings);
    connect(mediaPlayer_, &mplayer::quick::PlayerController::playbackLinkRequested, this,
            [this](const QString& url) { openMedia(url); }, Qt::QueuedConnection);
    bindNativePlaybackAssembly(*runner_, *mediaPlayer_);
    mediaPlayer_->showWindow();
    mediaPlayer_->startPlayer();
    return true;
}

bool MainWindow::closeMedia(bool forced) {
    const bool accepted = mediaPlayer_.isNull() || mediaPlayer_->requestClose();
    if (!accepted && !forced) {
        return false;
    }
    // A self-deleted dialog can still own a pending runtime wait.
    ++runtimeSeq_;
    runtimePending_ = false;
    releaseRuntimeResolution();
    if (!accepted) {
        // Visible GL teardown has faulted the driver; forced destruction must hide first.
        if (mediaPlayer_) mediaPlayer_->hideWindow();
        qWarning().noquote()
            << "mikai: forced media teardown (destruction cannot be refused; native claims "
               "are released only after the core is destroyed)";
    }
    // Release the old core before another player is created.
    delete mediaPlayer_.data();
    mediaPlayer_.clear();
    return true;
}

void MainWindow::requestMediaRuntime() {
    if (!mediaPlayer_) {
        return;
    }
    auto* dialog = mediaPlayer_.data();
    // The requested source is shown first, whatever happens below: the viewer
    // asked for this file and the window must not look empty while the runtime
    // is being settled.
    dialog->showWindow();
    if (mplayer::native::runtimeSelected()) {
        // A module is pinned already, so the only reason this player has no core
        // is the same open the dialog will retry itself.
        return;
    }
    if (runtimePending_) {
        // This dialog is already waiting. The dialog can ask more than once (an
        // open that failed while the wait holds, then a retry chip), so the ask
        // is answered with the wait's own status instead of a second resolution.
        dialog->showRuntimePendingStatus();
        return;
    }
    // One resolution per process. The app's own startup validation holds it
    // while it hashes the bundle, and a request that arrives during that window
    // joins it: the dialog shows what the resolution is doing and plays as soon
    // as the module is pinned, instead of being told the runtime is missing one
    // turn before it loads.
    if (mplayer::native::runtimeResolutionPending()) {
        runtimePending_ = true;
        runtimeResolutionHeld_ = false;
        runtimeResolution_ = mplayer::native::ResolutionLease();
        answerRuntimeWhenSettled();
        return;
    }
    // Nothing is running yet: this player asked before the startup validation had
    // taken its resolution. Taking it is the one way to answer the request at
    // all, and holding the lease is what lets the reply - or the disposal of this
    // player - hand the resolution back without guessing who owns it.
    runtimeResolution_ = mplayer::native::beginResolution();
    if (!runtimeResolution_) {
        // The one process resolution was taken between the check above and here,
        // so this request joins whatever is running now rather than competing
        // with it.
        runtimePending_ = true;
        runtimeResolutionHeld_ = false;
        answerRuntimeWhenSettled();
        return;
    }
    runtimeResolutionHeld_ = true;
    runtimePending_ = true;
    dialog->showRuntimePendingStatus();
    runMediaRuntimeResolution();
}

void MainWindow::runMediaRuntimeResolution() {
    const int seq = ++runtimeSeq_;
    const QPointer<MainWindow> self(this);
    const QPointer<mplayer::quick::PlayerController> target(mediaPlayer_.data());
    const mplayer::native::ResolutionLease lease = runtimeResolution_;
    // Validate the bundle off-thread; load the process-pinned module on the GUI thread.
    runner_->run(
        [] {
            return QVariant::fromValue(mplayer::native::resolveStoredRuntime());
        },
        [self, target, seq, lease](const QVariant& result) {
            if (self.isNull() || seq != self->runtimeSeq_) {
                // A discarded source must not commit into a replacement's runtime.
                mplayer::native::endResolution(lease);
                return;
            }
            if (target.isNull()) {
                self->runtimePending_ = false;
                self->releaseRuntimeResolution();
                return;
            }
            // Publish the terminal state before releasing this resolution.
            const mplayer::native::RuntimeSelection selection = mplayer::native::commitRuntime(
                result.value<mplayer::native::RuntimeSelection>());
            self->runtimePending_ = false;
            if (!selection.loaded) {
                // End the wait before formatting a terminal refusal: while the
                // lease is held the shared formatter deliberately says pending.
                self->releaseRuntimeResolution();
                const QString text =
                    mplayer::native::runtimeUnavailablePlaybackText(selection.reason);
                target->showError(text);
                return;
            }
            self->releaseRuntimeResolution();
            // The source this dialog actually asked for is the one that plays,
            // and it opens only after the module is pinned.
            target->startPlayer();
        },
        [self, target, seq, lease](const backend::Failure& failure) {
            if (self.isNull() || seq != self->runtimeSeq_) {
                mplayer::native::endResolution(lease);
                return;
            }
            self->runtimePending_ = false;
            if (target.isNull()) {
                self->releaseRuntimeResolution();
                return;
            }
            self->releaseRuntimeResolution();
            const QString text =
                mplayer::native::runtimeUnavailablePlaybackText(backend::failureLine(failure));
            target->showError(text);
        });
}

void MainWindow::answerRuntimeWhenSettled() {
    // The dialog is shown with the wait already on screen: a viewer who asked for
    // playback during startup validation must see the resolution that is running,
    // never a runtime reported as permanently missing.
    if (mediaPlayer_) {
        mediaPlayer_->showRuntimePendingStatus();
    }
    const int seq = runtimeSeq_;
    const QPointer<mplayer::quick::PlayerController> target(mediaPlayer_);
    mplayer::native::whenRuntimeResolutionFinishes(this, [this, seq, target] {
        if (seq != runtimeSeq_ || target.isNull() || target != mediaPlayer_) return;
        answerMediaRuntimeResolved();
    });
}

void MainWindow::releaseRuntimeResolution() {
    if (runtimeResolutionHeld_) {
        const mplayer::native::ResolutionLease lease = runtimeResolution_;
        runtimeResolutionHeld_ = false;
        runtimeResolution_ = mplayer::native::ResolutionLease();
        mplayer::native::endResolution(lease);
    }
}

void MainWindow::answerMediaRuntimeResolved() {
    // The wait is answered exactly once and only for the dialog that is still
    // open: the request sequence is bumped whenever the player is replaced or
    // closed, so a completion belonging to a source the viewer moved on from
    // plays nothing and says nothing.
    if (!runtimePending_) {
        return;
    }
    runtimePending_ = false;
    const QPointer<mplayer::quick::PlayerController> dialog = mediaPlayer_;
    if (dialog.isNull()) {
        return;
    }
    if (mplayer::native::runtimeSelected()) {
        // The requested source opens now that the module exists: startPlayer()
        // is the same call the dialog itself would retry, so the source that was
        // asked for is the one that plays.
        dialog->startPlayer();
        return;
    }
    // No module: the recorded terminal state names what was actually wrong, so
    // the failure is the one truth and never a generic one.
    dialog->showError(mplayer::native::runtimeUnavailablePlaybackText(
        mplayer::native::currentSelection().reason));
}

void MainWindow::ensureNativeComponents() {
    if (nativeMaintenancePending_) return;
    // Observed before the runtime check, so the device and the pack it resolves
    // to are named in the log even when the selection is Standard and the
    // component check returns immediately.
    const mplayer::native::GpuComputeCapability& gpu = mplayer::native::observeComputeCapability();
    const mplayer::native::ComponentPack* resource =
        mplayer::native::tensorRtResourcePackFor(gpu.smMajor, gpu.smMinor);
    qInfo().noquote() << "mikai: tensorrt component" << (resource == nullptr
                                                             ? QStringLiteral("none")
                                                             : resource->name);
    if (componentProvisioner_ == nullptr) return;
    // Only the muted dismissal is persisted; every other answer is re-decided
    // from the store's actual contents on the next launch.
    if (mplayer::native::nativeComponentsPromptDismissed()) {
        // A muted prompt is never the branch that starts work, so ensure() is
        // deliberately not called here, not even for its log line.
        qInfo() << "mikai: native components prompt muted by the viewer";
        return;
    }
    QString missing;
    const bool needs = componentProvisioner_->needsDownload(&missing);
    if (!needs) {
        // Log-only: this call is what writes "notNative"/"satisfied"/"noGpu"/
        // "noBundle" into mikai.log, and nothing is missing, so nothing submits.
        QString reason;
        if (!componentProvisioner_->ensure(&reason)) {
            qInfo().noquote() << "mikai: native components:" << reason;
        }
        return;
    }
    // ensure() may submit work only after the viewer chose Download, so the ask
    // is the gate; only the muted dismissal above is persisted. Heap and
    // parentless on purpose: this frame owns the box and reads its answer.
    const QPointer<MainWindow> self(this);
    auto* prompt = new QMessageBox(QMessageBox::Warning, tr("GPU components missing"),
                                   tr("The TensorRT packs this GPU needs are not installed:\n%1\n\n"
                                      "Without them, preparing a TensorRT engine fails.")
                                       .arg(missing),
                                   QMessageBox::NoButton);
    QPointer<QMessageBox> promptGuard(prompt);
    prompt->setObjectName(QStringLiteral("nativeComponentsPrompt"));
    QPushButton* download = prompt->addButton(tr("Download"), QMessageBox::AcceptRole);
    // A message box builds its own buttons, so the roles are stated on the
    // buttons it handed back rather than on a box Qt invented.
    download->setObjectName(QStringLiteral("nativeComponentsDownload"));
    theme::applyActionRole(download, theme::ActionRole::Primary);
    if (QAbstractButton* later = prompt->addButton(tr("Skip for now"), QMessageBox::RejectRole))
        theme::applyActionRole(later, theme::ActionRole::Secondary);
    if (QAbstractButton* never = prompt->addButton(tr("Skip and never ask"),
                                                   QMessageBox::DestructiveRole))
        theme::applyActionRole(never, theme::ActionRole::Ghost);
    prompt->setDefaultButton(download);
    pausePlaybackForComponentAsk(false);
    // This box was always owned by the shell itself, so keep that relation;
    // only the QObject ownership is gone.
    attachPromptOwner(prompt, this, /*preferActiveWindow=*/false);
    // A shell deleted programmatically ends the ask instead of leaving a nested
    // loop whose owner is gone.
    QObject::connect(this, &QObject::destroyed, prompt, [prompt] { prompt->reject(); });
    componentPrompt_ = prompt;
    prompt->exec();
    if (promptGuard.isNull()) {
        // The box was destroyed while its loop ran, so there is no answer to
        // read and none is invented: no download and no persisted dismissal.
        if (self.isNull()) return;
        componentPrompt_.clear();
        resumePlaybackAfterComponentAsk();
        return;
    }
    // Roles, not pointers: only QAbstractButton is declared here, and the role
    // is exactly the viewer's choice rather than which widget instance it was.
    const QMessageBox::ButtonRole chosen = prompt->buttonRole(prompt->clickedButton());
    delete promptGuard.data();
    if (self.isNull()) return;
    componentPrompt_.clear();
    switch (chosen) {
        case QMessageBox::DestructiveRole:
            mplayer::native::dismissNativeComponentsPrompt();
            qInfo() << "mikai: native components prompt dismissed by the viewer";
            break;
        case QMessageBox::AcceptRole: {
            // The one call that may submit work: the viewer just chose it.
            QString downloadReason;
            if (!componentProvisioner_->ensure(&downloadReason)) {
                qInfo().noquote() << "mikai: native components:" << downloadReason;
            }
            // The transfer keeps running on its own worker. Opening Settings
            // here used to cover the catalogue for the whole download.
            componentsTab_->syncAcquisitionState();
            break;
        }
        default:
            qInfo() << "mikai: native components download skipped for this run";
            break;
    }
    // The Download path resumes when the settings dialog it opened closes.
    // Skip, and a Download that never opened settings, resume here.
    resumePlaybackAfterComponentAsk();
}

void MainWindow::checkForUpdates(bool manual, bool forceChannelSwitch) {
    if (updateCheckInFlight_) {
        updateCheckManualRequested_ = updateCheckManualRequested_ || manual;
        if (forceChannelSwitch) updateCheckPendingChannelSwitch_ = true;
        return;
    }
    updateCheckInFlight_ = true;
    updateCheckManualRequested_ = manual;
    const backend::UpdateChannel channel = backend::parseUpdateChannel(
        QSettings().value(QString::fromLatin1(kUpdateChannel), QStringLiteral("stable")).toString());
    const auto alive = updateCheckAlive_;
    runner_->run(
        [channel, forceChannelSwitch] {
            const backend::UpdateCheckResult checked = backend::checkForUpdates(
                QStringLiteral(MIKAI_PROJECT_VERSION), channel,
                QStringLiteral(MIKAI_BUILD_REVISION), forceChannelSwitch);
            QVariantMap value;
            value.insert(QStringLiteral("status"), static_cast<int>(checked.status));
            value.insert(QStringLiteral("errorKind"), static_cast<int>(checked.errorKind));
            value.insert(QStringLiteral("errorDetail"), checked.errorDetail);
            value.insert(QStringLiteral("version"), checked.version);
            value.insert(QStringLiteral("url"), checked.releaseUrl);
            value.insert(QStringLiteral("forceSwitch"), forceChannelSwitch);
            return value;
        },
        [this, alive](const QVariant& value) {
            if (!alive->load()) return;
            updateCheckInFlight_ = false;
            if (std::exchange(updateCheckPendingChannelSwitch_, false)) {
                const bool pendingManual = std::exchange(updateCheckManualRequested_, false);
                checkForUpdates(pendingManual || true, true);
                return;
            }
            const bool manual = std::exchange(updateCheckManualRequested_, false);
            const auto status = static_cast<backend::UpdateCheckStatus>(
                value.toMap().value(QStringLiteral("status")).toInt());
            const QString version = value.toMap().value(QStringLiteral("version")).toString();
            const QUrl url = value.toMap().value(QStringLiteral("url")).toUrl();
            QSettings().setValue(QString::fromLatin1(kUpdateNotificationsLastChecked),
                                 QDateTime::currentDateTimeUtc());
            if (status == backend::UpdateCheckStatus::UpdateAvailable) {
                QSettings settings;
                if (manual || settings.value(QString::fromLatin1(kUpdateNotificationsEnabled), true)
                                  .toBool()) {
                    if (manual || settings.value(
                            QString::fromLatin1(kUpdateNotificationsDismissedVersion))
                                      .toString() != version) {
                        const bool forceSwitch = value.toMap().value(QStringLiteral("forceSwitch")).toBool();
                        const bool autoDownload =
                            settings.value(QString::fromLatin1(kUpdateAutoDownloadEnabled), false).toBool();
                        if (((forceSwitch && autoDownload) || (!manual && autoDownload)) &&
                            backend::isSelfUpdatable(backend::detectInstallKind())) {
                            startUpdateDownload(version, url, forceSwitch);
                        } else {
                            showUpdateResult(QStringLiteral("available"), version, url, manual);
                        }
                    }
                }
            } else if (manual) {
                QString detail;
                if (status != backend::UpdateCheckStatus::UpToDate) {
                    const auto errorKind = static_cast<backend::UpdateCheckErrorKind>(
                        value.toMap().value(QStringLiteral("errorKind")).toInt());
                    const QString rawDetail = value.toMap().value(QStringLiteral("errorDetail")).toString();
                    switch (errorKind) {
                        case backend::UpdateCheckErrorKind::Offline:
                            detail = tr("Could not reach GitHub. Check your internet connection and try again.");
                            break;
                        case backend::UpdateCheckErrorKind::Timeout:
                            detail = tr("The update check timed out while contacting GitHub. Please try again.");
                            break;
                        case backend::UpdateCheckErrorKind::RateLimited:
                            detail = tr("GitHub API rate limit reached. Please wait a few minutes and try again.");
                            break;
                        case backend::UpdateCheckErrorKind::NoReleasePublished:
                            detail = tr("No release is currently published for the selected update channel.");
                            break;
                        case backend::UpdateCheckErrorKind::InvalidResponse:
                            detail = tr("Received an unexpected release response from GitHub.");
                            break;
                        case backend::UpdateCheckErrorKind::HttpError:
                            detail = rawDetail.isEmpty()
                                         ? tr("GitHub returned an error while checking for updates.")
                                         : tr("GitHub returned %1 while checking for updates.").arg(rawDetail);
                            break;
                        default:
                            break;
                    }
                }
                showUpdateResult(status == backend::UpdateCheckStatus::UpToDate
                                     ? QStringLiteral("current") : QStringLiteral("failed"),
                                 version, url, true, detail);
            }
        },
        [this, alive](const backend::Failure&) {
            if (!alive->load()) return;
            updateCheckInFlight_ = false;
            if (std::exchange(updateCheckPendingChannelSwitch_, false)) {
                const bool pendingManual = std::exchange(updateCheckManualRequested_, false);
                checkForUpdates(pendingManual || true, true);
                return;
            }
            const bool manual = std::exchange(updateCheckManualRequested_, false);
            QSettings().setValue(QString::fromLatin1(kUpdateNotificationsLastChecked),
                                 QDateTime::currentDateTimeUtc());
            if (manual) showUpdateResult(QStringLiteral("failed"), {}, {}, true);
        });
}

void MainWindow::showUpdateResult(const QString& status, const QString& version,
                                  const QUrl& releaseUrl, bool manual,
                                  const QString& detail) {
    auto* dialog = new QMessageBox(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setIcon(status == QStringLiteral("available") ? QMessageBox::Information
                                                           : status == QStringLiteral("failed")
                                                                 ? QMessageBox::Warning
                                                                 : QMessageBox::Information);
    if (status == QStringLiteral("available")) {
        dialog->setWindowTitle(tr("Update available"));
        dialog->setText(tr("A newer version is available: %1 (current: %2).")
                            .arg(version, QStringLiteral(MIKAI_PROJECT_VERSION)));
        auto* dismissVersion = new QCheckBox(
            tr("Don't remind me about version %1").arg(version), dialog);
        dialog->setCheckBox(dismissVersion);
        if (backend::isSelfUpdatable(backend::detectInstallKind())) {
            QPushButton* downloadBtn = dialog->addButton(tr("Download & install"), QMessageBox::ActionRole);
            connect(downloadBtn, &QPushButton::clicked, this, [this, version, releaseUrl] {
                startUpdateDownload(version, releaseUrl);
            });
        }
        QPushButton* open = dialog->addButton(tr("Open release"), QMessageBox::AcceptRole);
        connect(open, &QPushButton::clicked, dialog, [releaseUrl] {
            const QString host = releaseUrl.host().toLower();
            if (releaseUrl.scheme() == QLatin1String("https") &&
                (host == QLatin1String("github.com") || host == QLatin1String("www.github.com")) &&
                releaseUrl.path().contains(QStringLiteral("/releases"))) {
                QDesktopServices::openUrl(releaseUrl);
            }
        });
        connect(dialog, &QMessageBox::finished, this, [dismissVersion, version] {
            if (dismissVersion->isChecked()) {
                QSettings().setValue(QString::fromLatin1(kUpdateNotificationsDismissedVersion),
                                     version);
            }
        });
    } else if (status == QStringLiteral("current")) {
        dialog->setWindowTitle(tr("You're up to date"));
        dialog->setText(tr("You are using the latest available version (%1).")
                            .arg(QStringLiteral(MIKAI_PROJECT_VERSION)));
    } else {
        dialog->setWindowTitle(tr("Update check failed"));
        dialog->setText(detail.isEmpty()
                            ? tr("Could not check for updates. Please try again later.")
                            : detail);
    }
    dialog->addButton(tr("Dismiss"), QMessageBox::RejectRole);
    Q_UNUSED(manual);
    dialog->setModal(false);
    dialog->show();
}

void MainWindow::startUpdateDownload(const QString& version, const QUrl& releaseUrl,
                                     bool forceChannelSwitch) {
    const backend::UpdateChannel channel = backend::parseUpdateChannel(
        QSettings().value(QString::fromLatin1(kUpdateChannel), QStringLiteral("stable")).toString());
    const auto kind = backend::detectInstallKind();
    if (!backend::isSelfUpdatable(kind)) {
        QMessageBox::information(
            this, tr("Update available"),
            tr("This installation is managed externally. Please update via your package manager or GitHub Releases."));
        return;
    }
    auto* progress = new QProgressDialog(
        tr("Downloading and verifying update %1…").arg(version), tr("Cancel"), 0, 100, this);
    progress->setWindowTitle(tr("Updating Mikai Ja Nai"));
    progress->setWindowModality(Qt::WindowModal);
    progress->setAutoClose(false);
    progress->setAutoReset(false);
    progress->show();

    const auto alive = updateCheckAlive_;
    auto cancelRequested = std::make_shared<std::atomic_bool>(false);
    auto progressAlive = std::make_shared<std::atomic_bool>(true);
    connect(progress, &QProgressDialog::canceled, this, [cancelRequested] {
        cancelRequested->store(true, std::memory_order_release);
    });
    connect(progress, &QObject::destroyed, this, [progressAlive] {
        progressAlive->store(false, std::memory_order_release);
    });
    QPointer<QProgressDialog> progressGuard(progress);
    QProgressDialog* progressRaw = progress;
    QObject* appTarget = QCoreApplication::instance();
    runner_->run(
        [kind, progressRaw, progressAlive, appTarget, channel, forceChannelSwitch, alive,
         cancelRequested] {
            const auto isCancelled = [alive, cancelRequested]() {
                return cancelRequested->load(std::memory_order_acquire) ||
                       !alive->load(std::memory_order_acquire);
            };
            const backend::UpdateCheckResult latest = backend::checkForUpdates(
                QStringLiteral(MIKAI_PROJECT_VERSION), channel,
                QStringLiteral(MIKAI_BUILD_REVISION), forceChannelSwitch);
            backend::StagedUpdate staged;
            QString error;
            const bool ok = backend::downloadAndVerifyUpdate(
                latest, kind,
                [progressRaw, progressAlive, appTarget](qint64 received, qint64 total) {
                    if (total <= 0 || appTarget == nullptr) return;
                    const int pct = static_cast<int>(qBound(qint64{0}, (received * 100) / total, qint64{100}));
                    QMetaObject::invokeMethod(
                        appTarget,
                        [progressRaw, progressAlive, pct] {
                            if (progressAlive->load(std::memory_order_acquire)) {
                                progressRaw->setValue(pct);
                            }
                        },
                        Qt::QueuedConnection);
                },
                &staged, &error, isCancelled);
            QVariantMap result;
            result.insert(QStringLiteral("ok"), ok);
            result.insert(QStringLiteral("error"), error);
            result.insert(QStringLiteral("stagedPath"), staged.stagedPath);
            result.insert(QStringLiteral("stagingDir"), staged.stagingDir);
            result.insert(QStringLiteral("assetName"), staged.assetName);
            result.insert(QStringLiteral("version"), staged.version);
            result.insert(QStringLiteral("kind"), static_cast<int>(staged.installKind));
            return result;
        },
        [this, alive, progressGuard, releaseUrl](const QVariant& value) {
            if (progressGuard) {
                progressGuard->close();
                progressGuard->deleteLater();
            }
            if (!alive->load()) return;
            const QVariantMap map = value.toMap();
            if (!map.value(QStringLiteral("ok")).toBool()) {
                QMessageBox::warning(
                    this, tr("Update failed"),
                    map.value(QStringLiteral("error")).toString());
                return;
            }
            backend::StagedUpdate staged;
            staged.stagedPath = map.value(QStringLiteral("stagedPath")).toString();
            staged.stagingDir = map.value(QStringLiteral("stagingDir")).toString();
            staged.assetName = map.value(QStringLiteral("assetName")).toString();
            staged.version = map.value(QStringLiteral("version")).toString();
            staged.installKind = static_cast<backend::InstallKind>(
                map.value(QStringLiteral("kind")).toInt());
            const auto answer = QMessageBox::question(
                this, tr("Update ready to install"),
                tr("Version %1 has been downloaded and verified (SHA-256). Restart now to apply the update?")
                    .arg(staged.version),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (answer == QMessageBox::Yes) {
                QString launchError;
                if (backend::launchUpdateInstaller(staged, QCoreApplication::applicationPid(), &launchError)) {
                    QApplication::quit();
                } else {
                    QMessageBox::warning(this, tr("Update failed"), launchError);
                }
            }
        },
        [this, alive, progressGuard](const backend::Failure& failure) {
            if (progressGuard) {
                progressGuard->close();
                progressGuard->deleteLater();
            }
            if (!alive->load()) return;
            QMessageBox::warning(this, tr("Update failed"), failure.message);
        });
}

void MainWindow::openCompanion() {
    if (!companion_) {
        companion_ = new CompanionSession(client_, this);
        connect(companion_, &CompanionSession::recentTitleLoaded, search_, &SearchPage::recordRecentTitle);
        connect(companion_, &CompanionSession::recentTitlesChanged, search_, &SearchPage::refreshSharedRecentTitles);
        connect(companion_, &CompanionSession::watchHistoryChanged, this, [this](const QString& ref) {
            if (title_ && (ref.isEmpty() || titleRef_ == ref)) title_->refreshSharedWatchHistory();
        });
        connect(companion_, &CompanionSession::favouriteTeamsChanged, this, [this] {
            if (title_) title_->refreshSharedFavouriteTeams();
        });
        // The token identifies one observed native source without exposing its
        // URL, local filename, pointer or epoch. All access is on the GUI thread.
        struct NativeSource {
            QPointer<mplayer::quick::PlayerController> player;
            quint64 epoch = 0;
            QString token;
        };
        const auto source = std::make_shared<NativeSource>();
        const auto currentPlayer = [this, source]() -> mplayer::quick::PlayerController* {
            auto* player = destroying_ ? nullptr : owningPlaybackPlayer(stack_ != nullptr ? stack_->currentWidget() : nullptr, mediaPlayer_.data());
            const auto epoch = player && player->session() ? player->session()->sourceEpoch() : 0;
            if (source->player != player || source->epoch != epoch) {
                source->player = player;
                source->epoch = epoch;
                source->token = player ? QUuid::createUuid().toString(QUuid::WithoutBraces) : QString();
            }
            return player;
        };
        const QStringList sections{QStringLiteral("customization/general"), QStringLiteral("customization/appearance"),
            QStringLiteral("access"), QStringLiteral("shortcuts"), QStringLiteral("processing"), QStringLiteral("upscalers"),
            QStringLiteral("components"), QStringLiteral("benchmark")};
        companion_->setDesktopBridge([currentPlayer, source, sections] {
            QJsonObject result{{QStringLiteral("settingsSections"), QJsonArray::fromStringList(sections)},
                {QStringLiteral("player"), QJsonValue(QJsonValue::Null)}};
            if (auto* player = currentPlayer()) {
                result.insert(QStringLiteral("player"), QJsonObject{{QStringLiteral("sourceToken"), source->token},
                    {QStringLiteral("caption"), player->localMedia() ? QCoreApplication::translate("CompanionSession", "Local video") : player->caption().left(300)},
                    {QStringLiteral("episode"), player->episodeLabel().left(100)}, {QStringLiteral("playing"), player->playing()},
                    {QStringLiteral("position"), player->position()}, {QStringLiteral("duration"), player->duration()},
                    {QStringLiteral("volume"), player->volume()}, {QStringLiteral("muted"), player->muted()},
                    {QStringLiteral("rate"), player->rate()}, {QStringLiteral("hasVideo"), player->hasVideo()},
                    {QStringLiteral("hasPreviousEpisode"), player->hasPreviousEpisode()},
                    {QStringLiteral("hasNextEpisode"), player->hasNextEpisode()},
                    {QStringLiteral("fullscreen"), player->fullscreen()}, {QStringLiteral("pip"), player->isPipActive()},
                    {QStringLiteral("processing"), QJsonObject{{QStringLiteral("presetId"), player->animeJanaiPresetId()},
                        {QStringLiteral("backend"), player->animeJanaiBackendName()}, {QStringLiteral("anime4kId"), player->anime4kChainId()}}}});
            }
            return result;
        }, [this, currentPlayer, source, sections](const QJsonObject& request) {
            if (destroying_) return false;
            const auto action = request.value(QStringLiteral("action")).toString();
            const auto keys = [&request](const QStringList& required, const QStringList& optional = {}) {
                for (const auto& key : required) if (!request.contains(key)) return false;
                for (auto it = request.cbegin(); it != request.cend(); ++it)
                    if (!required.contains(it.key()) && !optional.contains(it.key())) return false;
                return true;
            };
            const auto reveal = [this] {
                if (destroying_) return;
                if (isMinimized()) showNormal(); else show();
                raise();
                activateWindow();
            };
            if (action == QLatin1String("show") && keys({QStringLiteral("action")})) {
                QTimer::singleShot(0, this, reveal);
                return true;
            }
            if (action == QLatin1String("settings")) {
                const auto section = request.value(QStringLiteral("section")).toString();
                if (!keys({QStringLiteral("action"), QStringLiteral("section")}) || !sections.contains(section)) return false;
                QTimer::singleShot(0, this, [this, reveal, section] {
                    if (destroying_) return;
                    reveal();
                    openSettingsImpl(std::nullopt, {}, section == QLatin1String("components"), false, section);
                });
                return true;
            }
            if (action == QLatin1String("title")) {
                if (!keys({QStringLiteral("action"), QStringLiteral("ref")}, {QStringLiteral("provider"), QStringLiteral("team"),
                    QStringLiteral("episode"), QStringLiteral("timeSeconds"), QStringLiteral("releaseId")})) return false;
                static const QRegularExpression reference(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9_~.:-]{0,127}\\z"));
                PlaybackLink link;
                link.ref = request.value(QStringLiteral("ref")).toString();
                if (!reference.match(link.ref).hasMatch()) return false;
                for (const auto* name : {"provider", "team", "episode"})
                    if (request.contains(QString::fromLatin1(name)) && !request.value(QString::fromLatin1(name)).isString()) return false;
                link.provider = request.value(QStringLiteral("provider")).toString();
                link.teamSlug = request.value(QStringLiteral("team")).toString();
                link.episode = request.value(QStringLiteral("episode")).toString();
                if (request.contains(QStringLiteral("timeSeconds"))) {
                    const auto seconds = request.value(QStringLiteral("timeSeconds")).toDouble(-1);
                    if (!std::isfinite(seconds) || seconds < 0 || seconds > 86400 || std::floor(seconds) != seconds) return false;
                    link.timeSec = int(seconds);
                }
                const auto encoded = formatPlaybackLink(link);
                if (encoded.isEmpty()) return false;
                // Reuse the desktop deep-link validator and canonical provider.
                auto parsed = parsePlaybackLink(encoded);
                if (!parsed) return false;
                if (request.contains(QStringLiteral("releaseId"))) {
                    const auto value = request.value(QStringLiteral("releaseId"));
                    const auto releaseId = value.toString();
                    if (!value.isString() || releaseId.trimmed().isEmpty() || releaseId.size() > 256 ||
                        !parsed->hasPlaybackTarget()) return false;
                    for (const auto ch : releaseId)
                        if (!ch.isPrint()) return false;
                    parsed->releaseId = releaseId;
                }
                QTimer::singleShot(0, this, [this, reveal, link = *parsed] {
                    if (destroying_) return;
                    reveal();
                    openTitle(link.ref, {}, false, link.hasPlaybackTarget() ? std::optional<PlaybackLink>(link) : std::nullopt);
                });
                return true;
            }
            if (action == QLatin1String("media")) {
                const auto raw = request.value(QStringLiteral("url")).toString();
                const QUrl url(raw, QUrl::StrictMode);
                if (!keys({QStringLiteral("action"), QStringLiteral("url")}) || raw.size() > 8192 || raw.contains(QChar::Null) ||
                    !url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasFragment() || !backend::isSafeStreamUrl(raw)) return false;
                QTimer::singleShot(0, this, [this, reveal, url] {
                    if (destroying_) return;
                    reveal();
                    if (!openMedia(url.toString(QUrl::FullyEncoded))) return;
                    QUrl saved = url;
                    saved.setQuery(QString());
                    saved.setUserInfo({});
                    const auto value = saved.toString(QUrl::FullyEncoded);
                    QSettings settings;
                    auto history = settings.value(QString::fromUtf8(kMediaOpenUrlHistory)).toStringList();
                    history.removeAll(value);
                    history.prepend(value);
                    while (history.size() > 20) history.removeLast();
                    settings.setValue(QString::fromUtf8(kMediaOpenUrlHistory), history);
                });
                return true;
            }
            if (action != QLatin1String("player") ||
                !keys({QStringLiteral("action"), QStringLiteral("sourceToken"), QStringLiteral("command")}, {QStringLiteral("value")})) return false;
            auto* player = currentPlayer();
            if (!player || request.value(QStringLiteral("sourceToken")).toString() != source->token) return false;
            const auto command = request.value(QStringLiteral("command")).toString();
            const QStringList commands{QStringLiteral("show"), QStringLiteral("play"), QStringLiteral("pause"),
                QStringLiteral("seek"), QStringLiteral("volume"), QStringLiteral("mute"), QStringLiteral("rate"),
                QStringLiteral("previous"), QStringLiteral("next"), QStringLiteral("fullscreen"), QStringLiteral("pip"),
                QStringLiteral("compare"), QStringLiteral("clip"), QStringLiteral("information"), QStringLiteral("subtitles"), QStringLiteral("cast")};
            if (!commands.contains(command)) return false;
            const bool numeric = command == QLatin1String("seek") || command == QLatin1String("volume") || command == QLatin1String("rate");
            const auto amount = request.value(QStringLiteral("value")).toDouble(std::numeric_limits<double>::quiet_NaN());
            if (numeric && (!request.value(QStringLiteral("value")).isDouble() || !std::isfinite(amount))) return false;
            if (!numeric && request.contains(QStringLiteral("value"))) return false;
            if (command == QLatin1String("seek") && (player->duration() <= 0 || amount < 0 || amount > player->duration())) return false;
            if (command == QLatin1String("volume") && (amount < 0 || amount > 100)) return false;
            if (command == QLatin1String("rate") && (amount < .25 || amount > 4)) return false;
            if (command == QLatin1String("previous") && !player->hasPreviousEpisode()) return false;
            if (command == QLatin1String("next") && !player->hasNextEpisode()) return false;
            if ((command == QLatin1String("compare") || command == QLatin1String("clip") || command == QLatin1String("cast")) && !player->hasVideo()) return false;
            const auto token = source->token;
            QTimer::singleShot(0, this, [currentPlayer, source, token, command, amount] {
                auto* target = currentPlayer();
                if (!target || source->token != token) return;
                if (command == QLatin1String("show")) target->showWindow();
                else if (command == QLatin1String("play")) { if (!target->playing()) target->togglePlayPause(); }
                else if (command == QLatin1String("pause")) target->pauseIfPlaying();
                else if (command == QLatin1String("seek")) target->seekTo(amount);
                else if (command == QLatin1String("volume")) target->setVolume(amount);
                else if (command == QLatin1String("mute")) target->toggleMute();
                else if (command == QLatin1String("rate")) target->setRate(amount);
                else if (command == QLatin1String("previous")) target->goToPreviousEpisode();
                else if (command == QLatin1String("next")) target->goToNextEpisode();
                else if (command == QLatin1String("fullscreen")) target->toggleFullscreen();
                else if (command == QLatin1String("pip")) target->togglePip();
                else if (command == QLatin1String("compare")) target->openCompare();
                else if (command == QLatin1String("clip")) target->openClipWindow();
                else if (command == QLatin1String("information")) target->openMediaInformation();
                else if (command == QLatin1String("subtitles")) target->openSubtitleSearch();
                else if (command == QLatin1String("cast")) target->openCastDialog();
            });
            return true;
        });
    }
    companion_->show();
    companion_->raise();
    companion_->activateWindow();
}

void MainWindow::openSettings() {
    openSettingsImpl(std::nullopt, {});
}

void MainWindow::openComponentSettings() {
    openSettingsImpl(std::nullopt, {}, true);
}

void MainWindow::openGenreSearch(const QString& genre) {
    if (genre.trimmed().isEmpty()) return;
    if (!disposeTitle()) return;
    titleHistory_.clear();
    titleRef_.clear();
    titlePoster_.clear();
    stack_->setCurrentWidget(search_);
    search_->searchGenre(genre);
}

void MainWindow::openAccessSettings() {
    openSettingsImpl(std::nullopt, QPointer<mplayer::quick::PlayerController>(), false, false,
                     QStringLiteral("access"));
}

void MainWindow::openUpscalerSettings() {
    openSettingsImpl(std::nullopt, QPointer<mplayer::quick::PlayerController>(), false, false,
                     QStringLiteral("upscalers"));
}

void MainWindow::openSettingsForIntent(
    mplayer::shell::ProcessingSettingsIntent intent,
    QPointer<mplayer::quick::PlayerController> core) {
    openSettingsImpl(intent, core);
}

void MainWindow::refreshComponentInventory() {
    if (componentsTab_ != nullptr) componentsTab_->refresh();
}

void MainWindow::setNativeMaintenancePending(bool pending) {
    if (nativeMaintenancePending_ == pending) return;
    nativeMaintenancePending_ = pending;
    if (!pending) refreshComponentInventory();
}

void MainWindow::offerAnimeJanaiSetup() {
    if (destroying_) return;
    if (setupDeclined_ || setupPromptOffered_ || componentsTab_ == nullptr) return;
    if (nativeMaintenancePending_) {
        deferredSetupRequested_ = true;
        return;
    }
    if (setupPromptScheduled_) return;
    setupPromptScheduled_ = true;
    // The ask runs its own nested loop, so the queued turn keeps it out of the
    // caller's frame: that caller - a player's button handler or the inventory
    // signal - may be deleted before the loop returns. Whether Settings is open
    // is read in that turn, so no offer answers for a dialog that opened since.
    QTimer::singleShot(0, this, [this] {
        setupPromptScheduled_ = false;
        showAnimeJanaiSetupPrompt(settingsDialog_.isNull() ? nullptr : settingsDialog_.data());
    });
}

void MainWindow::showAnimeJanaiSetupPrompt(SettingsDialog* settings) {
    if (destroying_) return;
    if (setupDeclined_ || setupPromptOffered_ || componentsTab_ == nullptr) return;
    if (nativeMaintenancePending_) {
        deferredSetupRequested_ = true;
        return;
    }
    if (componentsTab_->acquisitionRunning()) return;
    // Consume the request only when its fresh inventory can be evaluated. An
    // older scan may have queued this turn just before the follow-up started.
    deferredSetupRequested_ = false;
    // Both ends of the nested loop are guarded: this window may be deleted
    // while the ask owns the loop, and the caller's dialog may be gone before
    // the answer is read.
    const QPointer<MainWindow> self(this);
    const QPointer<SettingsDialog> settingsGuard(settings);
    // Only the snapshot ComponentStoreTab's worker published is used; the
    // stores are never probed on the GUI thread.
    const QString promptBody = componentsTab_->setupPrompt();
    if (promptBody.isEmpty()) return;
    // AnimeJaNai stays released after this ask, so the viewer keeps watching on
    // a shader while the packs download; the pause itself happens only when a
    // video is already playing.
    pausePlaybackForComponentAsk(true);
    // Heap and parentless on purpose: this frame owns the dialog and deletes it
    // after the loop, with attachPromptOwner supplying only the native owner.
    auto* dialog = new QDialog();
    QPointer<QDialog> dialogGuard(dialog);
    dialog->setObjectName(QStringLiteral("animeJanaiSetupPrompt"));
    dialog->setWindowTitle(tr("Optional AI upscaling"));
    dialog->setModal(true);

    auto* layout = new QVBoxLayout(dialog);
    auto* heading = new QLabel(tr("Optional AI upscaling"), dialog);
    QFont headingFont = heading->font();
    headingFont.setBold(true);
    heading->setFont(headingFont);
    layout->addWidget(heading);

    auto* body = new QLabel(promptBody, dialog);
    body->setTextFormat(Qt::RichText);
    body->setWordWrap(true);
    layout->addWidget(body);

    auto* buttons = new QDialogButtonBox(dialog);
    auto* install = buttons->addButton(tr("Download"), QDialogButtonBox::AcceptRole);
    install->setObjectName(QStringLiteral("setupInstallButton"));
    theme::applyActionRole(install, theme::ActionRole::Primary);
    auto* notNow = buttons->addButton(tr("Not now"), QDialogButtonBox::RejectRole);
    theme::applyActionRole(notNow, theme::ActionRole::Secondary);
    install->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    notNow->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    layout->addWidget(buttons);
    install->setDefault(true);

    // Native ownership and placement only; see attachPromptOwner.
    const mplayer::quick::PlayerController* askingPlayer = owningPlaybackPlayer(
        stack_ != nullptr ? stack_->currentWidget() : nullptr, mediaPlayer_.data());
    attachPromptOwner(dialog, this, /*preferActiveWindow=*/true,
                      askingPlayer != nullptr ? askingPlayer->window() : nullptr);

    setupPromptOffered_ = true;
    bool installChosen = false;
    bool notNowChosen = false;
    connect(install, &QPushButton::clicked, dialog, [dialog, &installChosen] {
        installChosen = true;
        dialog->accept();
    });
    connect(notNow, &QPushButton::clicked, dialog, [dialog, &notNowChosen] {
        notNowChosen = true;
        dialog->reject();
    });
    // A shell deleted programmatically ends the ask: the dialog is not its
    // child, so this is what stops it outliving the window that asked.
    QObject::connect(this, &QObject::destroyed, dialog, [dialog] { dialog->reject(); });
    setupPrompt_ = dialog;
    dialog->exec();
    if (dialogGuard.isNull()) {
        // Destroyed while its loop ran: neither answer was given, so nothing
        // installs and nothing is declined.
        if (self.isNull()) return;
        setupPrompt_.clear();
        if (settingsGuard.isNull()) resumePlaybackAfterComponentAsk();
        return;
    }
    delete dialogGuard.data();
    if (self.isNull()) return;
    setupPrompt_.clear();
    if (installChosen) {
        if (!settingsGuard.isNull()) {
            settingsGuard->showComponentsTab();
            settingsGuard->installRecommended();
        } else {
            openSettingsImpl(std::nullopt, {}, true, true);
        }
    } else if (notNowChosen) {
        setupDeclined_ = true;
    }
    // An ask opened from inside Settings resumes when that dialog closes;
    // resuming now would start the video behind the still-modal page.
    if (settingsGuard.isNull()) resumePlaybackAfterComponentAsk();
}

void MainWindow::pausePlaybackForComponentAsk(bool releaseAnimeJanai) {
    if (componentAskHeld_) {
        // A second prompt opened from inside the first (both run at startup)
        // must not upgrade the first prompt's release decision: the resume the
        // first prompt expects would then clear AnimeJaNai the viewer never
        // answered about. Only the prompt that owns the hold may extend it, and
        // that is never the case here because a nested prompt never takes it
        // back over. Keep the original decision untouched.
        return;
    }
    mplayer::quick::PlayerController* player = owningPlaybackPlayer(
        stack_ != nullptr ? stack_->currentWidget() : nullptr, mediaPlayer_.data());
    const bool paused = player != nullptr && player->pauseIfPlaying();
    if (!paused && !releaseAnimeJanai) return;
    componentAskHeld_ = true;
    componentAskPlayer_ = player;
    componentAskMediaPath_ = player != nullptr ? player->mediaPath() : QString();
    componentAskSourceEpoch_ =
        player != nullptr && player->session() != nullptr ? player->session()->sourceEpoch() : 0;
    componentAskPausedPlayback_ = paused;
    componentAskReleaseAnimeJanai_ = releaseAnimeJanai;
}

void MainWindow::resumePlaybackAfterComponentAsk() {
    if (!componentAskHeld_) return;
    const bool releaseAnimeJanai = componentAskReleaseAnimeJanai_;
    const bool paused = componentAskPausedPlayback_;
    const QPointer<mplayer::quick::PlayerController> player = componentAskPlayer_;
    componentAskHeld_ = false;
    componentAskPausedPlayback_ = false;
    componentAskReleaseAnimeJanai_ = false;
    componentAskPlayer_.clear();
    const QString heldMediaPath = std::exchange(componentAskMediaPath_, QString());
    const quint64 heldSourceEpoch = std::exchange(componentAskSourceEpoch_, quint64{0});
    if (player.isNull() || player->mediaPath() != heldMediaPath ||
        player->session() == nullptr || player->session()->sourceEpoch() != heldSourceEpoch) {
        return;
    }
    // Clear the missing AnimeJaNai request before playback resumes, so the
    // failure row does not come back over a shader the viewer is watching.
    if (releaseAnimeJanai) player->applyAnimeJanaiRequest(QString());
    if (paused) player->resumePlayback();
}

void MainWindow::noteComponentAcquisition(const QString& status, bool started, int percent) {
    Q_UNUSED(started);
    if (acquisitionBar_ == nullptr) return;
    acquisitionStatus_->setText(status);
    if (acquisitionProgress_ != nullptr) {
        // -1 is the honest "cannot say how much is left" state: an indeterminate
        // line moves, a determinate one fills as bytes arrive.
        if (percent >= 0) {
            acquisitionProgress_->setRange(0, 100);
            acquisitionProgress_->setValue(percent);
        } else {
            acquisitionProgress_->setRange(0, 0);
        }
    }
    // The player covers this window: mirror the same line into it so a viewer
    // watching a video still sees the download moving.
    if (auto* player = currentMediaPlayer(); player != nullptr) {
        player->setBackgroundActivity(percent >= 0
                                          ? tr("%1 (%2%)").arg(status).arg(percent)
                                          : status);
    }
    if (auto* cancel = acquisitionBar_->findChild<QPushButton*>(
            QStringLiteral("componentAcquisitionCancel"))) {
        cancel->show();
    }
    acquisitionBar_->show();
}

void MainWindow::releaseSettingsForAcquisition() {
    const QPointer<SettingsDialog> dialog = settingsDialog_;
    if (dialog.isNull()) return;
    QTimer::singleShot(0, this, [dialog] {
        if (dialog.isNull()) return;
        dialog->done(QDialog::Rejected);
    });
}

void MainWindow::noteComponentAcquisitionIdle() {
    if (acquisitionBar_ == nullptr || componentsTab_ == nullptr) return;
    const QString key = componentsTab_->statusKey();
    const bool failure = !key.isEmpty() &&
                         key != QStringLiteral("native.components.cancelled");
    // A failure has to stay readable after Settings has already closed.
    // Cancel dismisses it; a cancelled or finished run just leaves.
    if (auto* player = currentMediaPlayer(); player != nullptr) player->setBackgroundActivity({});
    if (!failure) {
        acquisitionBar_->hide();
        return;
    }
    acquisitionStatus_->setText(componentsTab_->statusReason());
    acquisitionBar_->show();
}

void MainWindow::openSettingsImpl(std::optional<mplayer::shell::ProcessingSettingsIntent> intent,
                                  QPointer<mplayer::quick::PlayerController> preferredCore,
                                  bool showComponentsFirst,
                                  bool installAnimeJanaiRecommended,
                                  const QString& initialPage) {
    if (destroying_) return;
    if (!settingsDialog_.isNull()) {
        settingsDialog_->raise();
        settingsDialog_->activateWindow();
        if (showComponentsFirst) settingsDialog_->showComponentsTab();
        else if (!initialPage.isEmpty()) settingsDialog_->showPage(initialPage);
        if (installAnimeJanaiRecommended) settingsDialog_->installRecommended();
        // A remedy pressed while Settings is already open must not vanish: the
        // live dialog has its preparation providers installed, so the intent is
        // forwarded to it the same way the fresh path dispatches one turn later.
        if (intent.has_value()) {
            const mplayer::shell::ProcessingSettingsIntent requested = *intent;
            const QPointer<SettingsDialog> target = settingsDialog_;
            QTimer::singleShot(0, this, [target, requested] {
                if (!target.isNull()) target->applyProcessingIntent(requested);
            });
        }
        return;
    }
    // The shortcuts overlay is a focus-stealing child of the search page that
    // never closes itself. Left open under modal Settings it keeps keyboard
    // focus while the dialog owns the window, and after the dialog closes the
    // window reads enabled while its controls answer to the orphan.
    if (search_ != nullptr) search_->closeTransientOverlays();
    SettingsDialog dialog(client_, *runner_, this, componentsTab_);
    settingsDialog_ = &dialog;
    dialog.setComponentProvisioner(componentProvisioner_);
    connect(&dialog, &SettingsDialog::updateChannelChanged, this,
            [this](const QString&) { checkForUpdates(/*manual=*/true, /*forceChannelSwitch=*/true); });
    connect(&dialog, &SettingsDialog::componentsTabOpened, this,
            [this](SettingsDialog* settings) {
                if (componentsTab_ == nullptr) return;
                if (componentsTab_->inventoryReady()) {
                    offerAnimeJanaiSetup();
                    return;
                }
                connect(componentsTab_, &ComponentStoreTab::inventoryUpdated, settings,
                        [this] { offerAnimeJanaiSetup(); }, Qt::SingleShotConnection);
            });
    if (showComponentsFirst) {
        dialog.showComponentsTab();
    } else if (!initialPage.isEmpty()) {
        dialog.showPage(initialPage);
    }
    if (installAnimeJanaiRecommended) {
        dialog.installRecommended();
    }

    // Every preparation fact is resolved live at the moment it is asked for. A
    // captured pointer, a visibility test or a cached context would answer for
    // the wrong core as soon as PiP takes the float over, so the owner is a
    // callable rather than a value.
    const QPointer<SettingsDialog> settings(&dialog);
    auto job = std::make_shared<SettingsNativeJob>();
    const auto owningCore = [this, preferredCore, intent]() -> mplayer::quick::PlayerController* {
        if (!preferredCore.isNull() && preferredCore->hasActiveSource()) {
            return preferredCore.data();
        }
        if (intent.has_value()) return nullptr;
        return owningPlaybackPlayer(stack_ != nullptr ? stack_->currentWidget() : nullptr,
                                    mediaPlayer_.data());
    };
    if (!preferredCore.isNull() && preferredCore->hasActiveSource()) {
        const bool paused = preferredCore->pauseIfPlaying();
        if (paused) {
            componentAskHeld_ = true;
            componentAskPlayer_ = preferredCore;
            componentAskMediaPath_ = preferredCore->mediaPath();
            componentAskSourceEpoch_ =
                preferredCore->session() != nullptr ? preferredCore->session()->sourceEpoch() : 0;
            componentAskPausedPlayback_ = true;
            componentAskReleaseAnimeJanai_ = false;
        }
    } else {
        pausePlaybackForComponentAsk(false);
    }

    // The backend an explicit preparation should align the core to, read live at
    // the moment it is asked for: the settings panel's UNSAVED provider choice
    // when one is selected, otherwise the stored preference. Never the effective
    // plan's provider - that may differ from what the viewer just asked for.
    const auto desiredBackend = [settings]() -> mplayer::native::Backend {
        // The dialog already resolves the fallback itself - the panel's unsaved
        // choice when one is made, the stored preference otherwise - so this asks
        // once and takes the answer, rather than re-deriving a default here and
        // risking a second one that disagrees with the dialog's.
        return settings->nativePreparationDesiredBackend();
    };

    // Readiness: a real playing or paused source exists, so Prepare may be armed
    // before any device fact has been observed. This arms nothing.
    dialog.setNativePreparationSourcePresence([owningCore](QString* reasonKey, QString* reason) {
        mplayer::quick::PlayerController* player = owningCore();
        if (player != nullptr && player->hasActiveSource()) {
            return true;
        }
        if (reasonKey != nullptr) *reasonKey = QStringLiteral("native.prepare.source");
        if (reason != nullptr) {
            *reason = tr("No playback core has an active source to prepare from.");
        }
        return false;
    });

    // A context already observed is pulled straight from the owning core; this is
    // never a cached value and never a guess.
    dialog.setNativePreparationContextProvider([owningCore]() {
        mplayer::quick::PlayerController* player = owningCore();
        return player != nullptr
                   ? player->nativePreparationContext()
                   : std::optional<mplayer::native::NativePreparationContext>{};
    });

    // The explicit Prepare click arms the owning core's probe and waits, bounded,
    // for the first context that core actually observes. Opening the settings
    // page never reaches this path.
    auto contextTimer = std::make_shared<QTimer>();
    contextTimer->setInterval(100);
    QObject::connect(contextTimer.get(), &QTimer::timeout, &dialog,
                     [job, owningCore, contextTimer, settings, desiredBackend]() {
        if (settings.isNull()) {
            contextTimer->stop();
            return;
        }
        mplayer::quick::PlayerController* player = owningCore();
        if (player == nullptr || !player->hasActiveSource()) {
            contextTimer->stop();
            settings->failNativePreparationContext(
                QStringLiteral("native.prepare.core"),
                tr("No playback core owns the current source any more."));
            return;
        }
        if (job->core != player) {
            // The owning core changed (PiP, or another episode): arm the one that
            // owns playback now rather than waiting on the previous core.
            job->core = player;
            // The probe is aligned to the DESIRED backend - the panel's unsaved
            // provider choice when one is selected, otherwise the stored
            // preference - never to whatever plan happens to be admitted. A
            // TensorRT request therefore aligns the core to a real CUDA decoder
            // (or refuses by name) before the filter observes anything.
            player->armNativeProbe(desiredBackend());
        }
        const std::optional<mplayer::native::NativePreparationContext> context =
            player->nativePreparationContext();
        if (context.has_value()) {
            contextTimer->stop();
            settings->deliverNativePreparationContext(*context);
            return;
        }
        if (job->deadline.elapsed() >= kNativeContextWaitMs) {
            contextTimer->stop();
            settings->failNativePreparationContext(
                QStringLiteral("native.prepare.contextTimeout"),
                tr("The playback core did not report its source and device in time."));
        }
    });
    dialog.setNativePreparationContextRequest([job, contextTimer](quint64 generation) {
        job->generation = generation;
        job->deadline.restart();
        job->core.clear();
        contextTimer->start();
    });

    // One capture per request, through the controller's own forward so it follows the
    // owning core across PiP. An interpolation stage's second frame must be a
    // different observation of the SAME source: an unchanged position is a
    // duplicate and a changed source epoch is a different episode of the same
    // geometry, so both are refused by name instead of delivered as a pair.
    dialog.setNativePreparationFrameRequest(
        [job, owningCore, settings](int frameIndex, quint64 generation) {
            if (settings.isNull()) {
                return;
            }
            for (const QMetaObject::Connection& connection : job->frameConnections) {
                QObject::disconnect(connection);
            }
            job->frameConnections.clear();
            mplayer::quick::PlayerController* player = owningCore();
            if (player == nullptr || !player->hasActiveSource()) {
                settings->failNativePreparationFrame(
                    frameIndex, QStringLiteral("native.reference.noCore"),
                    tr("No playback core owns the current source any more."));
                return;
            }
            job->frameIndex = frameIndex;
            job->generation = generation;
            job->core = player;
            const QPointer<mplayer::quick::PlayerController> core(player);
            job->frameConnections.append(QObject::connect(
                player, &mplayer::quick::PlayerController::nativeReferenceFrameReady, settings.data(),
                [job, settings, core, owningCore, frameIndex, generation](
                    const mplayer::native::FrameFixture& frame, quint64 sourceEpoch,
                    double framePosition, int reportedIndex,
                    std::optional<mplayer::native::Rational> frameFps) {
                    if (settings.isNull() || core.isNull() || core != job->core ||
                        frameIndex != job->frameIndex || generation != job->generation ||
                        !core->hasActiveSource() || owningCore() != core.data()) {
                        return;
                    }
                    // The index is echoed back; a mismatch means this answer belongs
                    // to a request this job already moved past.
                    if (reportedIndex != job->frameIndex) {
                        return;
                    }
                    if (frameIndex > 0 && job->havePosition) {
                        // A different source epoch is a different source, so two
                        // frames from two episodes of the same geometry are not a
                        // pair even though the size matches.
                        if (sourceEpoch != job->lastPositionEpoch) {
                            settings->failNativePreparationFrame(
                                frameIndex, QStringLiteral("native.reference.sourceChanged"),
                                tr("The source changed between an interpolation stage's two "
                                   "frames, so they are not a pair."));
                            return;
                        }
                        if (framePosition == job->lastPosition) {
                            settings->failNativePreparationFrame(
                                frameIndex, QStringLiteral("native.reference.duplicate"),
                                tr("The core returned the same observation twice for an "
                                   "interpolation stage's second frame."));
                            return;
                        }
                    }
                    job->lastPositionEpoch = sourceEpoch;
                    job->lastPosition = framePosition;
                    job->havePosition = true;
                    settings->deliverNativePreparationFrame(frameIndex, frame, sourceEpoch,
                                                            framePosition);
                }));
            job->frameConnections.append(QObject::connect(
                player, &mplayer::quick::PlayerController::nativeReferenceFrameFailed, settings.data(),
                [job, settings, core, owningCore, frameIndex, generation](
                    const QString& reasonKey, const QString& reason, int reportedIndex) {
                    if (settings.isNull() || core.isNull() || core != job->core ||
                        frameIndex != job->frameIndex || generation != job->generation ||
                        !core->hasActiveSource() || owningCore() != core.data()) {
                        return;
                    }
                    if (reportedIndex != job->frameIndex) {
                        return;
                    }
                    settings->failNativePreparationFrame(frameIndex, reasonKey, reason);
                }));
            // The index is the request: it is what makes an interpolation stage's
            // second capture an adjacent frame instead of a second copy of the
            // first.
            player->requestNativeReferenceFrame(frameIndex);
        });

    // A TensorRT build runs for minutes inside this modal dialog, so its progress
    // is mirrored into the player's own always-on-top preparation window: the
    // viewer keeps seeing the picture and the work at the same time, and the
    // window outlives the dialog because the core it belongs to does.
    //
    // The player that starts a build owns its preparation window through progress,
    // completion and dismissal. PiP changes presentation on that same controller;
    // a later playback owner must not receive this build's events.
    connect(&dialog, &SettingsDialog::nativePreparationStarted, &dialog, [this, owningCore, &dialog] {
        if (mplayer::quick::PlayerController* core = owningCore(); core != nullptr) {
            // Retained with the surface it reached, so a language switch re-words
            // the window that is up instead of starting anything.
            enginePreparationStarted_ = true;
            enginePreparationSettled_ = false;
            enginePreparationOk_ = false;
            enginePreparationCore_ = core;
            if (enginePreparationVisibilityConnection_) {
                disconnect(enginePreparationVisibilityConnection_);
            }
            const QPointer<mplayer::quick::PlayerController> target(core);
            enginePreparationVisibilityConnection_ =
                connect(core, &mplayer::quick::PlayerController::preparationChanged, this,
                        [this, target] {
                            if (target.isNull() || enginePreparationCore_ != target ||
                                target->enginePreparationVisible() || enginePreparationSettled_) {
                                return;
                            }
                            enginePreparationStarted_ = false;
                            enginePreparationSettled_ = false;
                            enginePreparationCore_.clear();
                            enginePreparationVisibilityConnection_ = {};
                        });
            connect(core, &mplayer::quick::PlayerController::enginePreparationCancelRequested,
                    &dialog, &SettingsDialog::cancelNativePreparation, Qt::UniqueConnection);
            core->beginEnginePreparation(enginePreparationTitle());
        }
    });
    connect(&dialog, &SettingsDialog::nativePreparationProgress, this,
            [this](int stageIndex, int stageCount, const QString& phase,
                   const QString& detail) {
                mplayer::quick::PlayerController* core = enginePreparationCore_.data();
                if (enginePreparationStarted_ && core != nullptr &&
                    core->enginePreparationVisible()) {
                    core->updateEnginePreparation(stageIndex, stageCount, phase, detail);
                }
            });
    connect(&dialog, &SettingsDialog::nativePreparationFinished, this, [this](bool ok) {
        mplayer::quick::PlayerController* core = enginePreparationCore_.data();
        if (enginePreparationStarted_ && core != nullptr &&
            core->enginePreparationVisible()) {
            enginePreparationSettled_ = true;
            enginePreparationOk_ = ok;
            core->endEnginePreparation(ok, enginePreparationSummary(ok));
        } else {
            enginePreparationStarted_ = false;
            enginePreparationSettled_ = false;
            enginePreparationCore_.clear();
        }
    });
    // The context wait ends with the preparation, whoever ended it: a cancelled
    // probe (or a refusal) has no context left to deliver, and a timer still
    // counting to its own deadline would report a timeout for a wait that is
    // already over.
    connect(&dialog, &SettingsDialog::nativePreparationFinished, contextTimer.get(),
            [contextTimer](bool) { contextTimer->stop(); });

    // The window's Cancel reaches the build's own cancellation gate through the
    // dialog that owns it. The core on screen is the one that raised it.
    if (mplayer::quick::PlayerController* core = owningCore(); core != nullptr) {
        connect(core, &mplayer::quick::PlayerController::enginePreparationCancelRequested, &dialog,
                &SettingsDialog::cancelNativePreparation, Qt::UniqueConnection);
    }

    // A remedy is dispatched only after every provider above is installed, so the
    // existing preparation command runs with the live context callbacks already
    // answering, and only for a remedy the viewer actually pressed. Opening the
    // settings surface on its own reaches nothing below.
    if (intent.has_value()) {
        const mplayer::shell::ProcessingSettingsIntent requested = *intent;
        const QPointer<SettingsDialog> target(&dialog);
        // Deferred one turn so the dialog is on screen with its providers already
        // connected when the command runs.
        QTimer::singleShot(0, &dialog, [target, requested] {
            if (!target.isNull()) {
                target->applyProcessingIntent(requested);
            }
        });
    }

    // Bind the modal Settings window to the actual native player window, not
    // only to MainWindow's QWidget parent. This preserves stacking across
    // fullscreen and auxiliary player windows.
    mplayer::quick::PlayerController* settingsOwner = owningPlaybackPlayer(
        stack_ != nullptr ? stack_->currentWidget() : nullptr, mediaPlayer_.data());
    if (settingsOwner == nullptr && mediaPlayer_ && mediaPlayer_->isWindowVisible()) {
        settingsOwner = mediaPlayer_.data();
    }
    if (settingsOwner != nullptr && settingsOwner->window() != nullptr) {
        dialog.winId();
        if (dialog.windowHandle() != nullptr) {
            dialog.windowHandle()->setTransientParent(settingsOwner->window());
        }
    }
    const auto refreshCommittedSettings = [this, &owningCore] {
        if (search_ != nullptr) {
            search_->refreshFeedSettings();
        }
        QSet<mplayer::quick::PlayerController*> controllers;
        if (mplayer::quick::PlayerController* core = owningCore(); core != nullptr) {
            controllers.insert(core);
        }
        if (!mediaPlayer_.isNull()) {
            controllers.insert(mediaPlayer_.data());
        }
        if (stack_ != nullptr) {
            const auto children = stack_->findChildren<mplayer::quick::PlayerController*>();
            for (mplayer::quick::PlayerController* child : children) {
                if (child != nullptr) controllers.insert(child);
            }
        }
        for (mplayer::quick::PlayerController* controller : controllers) {
            controller->refreshStoredSettings();
        }
    };
    connect(&dialog, &SettingsDialog::settingsSaved, this, refreshCommittedSettings);

    // Since 25bc266 Save commits without closing, exec() never returns
    // Accepted, so refreshCommittedSettings runs both live on settingsSaved and
    // once more when the dialog closes.
    dialog.exec();
    settingsDialog_.clear();
    resumePlaybackAfterComponentAsk();
    refreshCommittedSettings();
}

bool MainWindow::openTitle(const QString& ref, const QString& poster, bool preserveHistory,
                           std::optional<PlaybackLink> pendingLink) {
    if (destroying_ || ref.isEmpty()) {
        return false;
    }
    // The page being replaced has to acknowledge the close of every player it
    // owns first; a refusal keeps that page and cancels this navigation, so the
    // history is left exactly as it was.
    if (!disposeTitle()) {
        qWarning().noquote()
            << "mikai: title navigation refused (previous page's native stop unsettled)";
        return false;
    }
    if (!preserveHistory) {
        titleHistory_.clear();
    }
    titleRef_ = ref;
    titlePoster_ = poster;
    // The card's detail lookup usually already landed for this ref, so hand it
    // over and skip the redundant getAnime inside the title page.
    const backend::AnimeDetail* hint = search_->cachedDetail(ref);
    title_ = new TitlePage(*runner_, client_, *qualityCache_, ref, poster,
                           hint != nullptr ? *hint : backend::AnimeDetail(), stack_,
                           pendingLink);
    // Queued routing avoids deleting the originating player inside its drop handler.
    connect(title_, &TitlePage::playbackLinkRequested, this,
            [this](const QString& url) { openMedia(url); }, Qt::QueuedConnection);
    connect(title_, &TitlePage::backRequested, this, &MainWindow::goSearch);
    connect(title_, &TitlePage::homeRequested, this, &MainWindow::goHome);
    connect(title_, &TitlePage::settingsRequested, this, &MainWindow::openSettings);
    connect(title_, &TitlePage::accessSettingsRequested, this,
            &MainWindow::openAccessSettings);
    // An episode player's processing-failure remedy reaches the same Processing
    // surface as the standalone player's, aimed at the dialog that raised it.
    // The pointer is only used as a QPointer, so a closed or replaced player is
    // never asked for preparation facts.
    connect(title_, &TitlePage::playerProcessingSettingsRequested, this,
            [this](mplayer::quick::PlayerController* player,
                   mplayer::shell::ProcessingSettingsIntent intent) {
                openSettingsForIntent(intent, QPointer<mplayer::quick::PlayerController>(player));
            });
    connect(title_, &TitlePage::playerComponentSetupRequested,
            this, [this] { offerAnimeJanaiSetup(); });
    connect(title_, &TitlePage::relatedOpenRequested, this,
            [this](const QString& target, const QString& targetPoster) {
                openRelated(target, targetPoster);
            });
    connect(title_, &TitlePage::recentTitleLoaded, search_, &SearchPage::recordRecentTitle);
    connect(title_, &TitlePage::genreRequested, this, &MainWindow::openGenreSearch);
    connect(title_, &TitlePage::catalogueRequested, this,
            [this](const backend::AnimeQuery& criteria) {
                if (!disposeTitle()) return;
                titleHistory_.clear();
                titleRef_.clear();
                titlePoster_.clear();
                stack_->setCurrentWidget(search_);
                search_->searchCatalogue(criteria);
            });
    connect(title_, &TitlePage::teamRequested, this, [this](const QString& ref) {
        if (!disposeTitle()) return;
        titleHistory_.clear();
        titleRef_.clear();
        titlePoster_.clear();
        stack_->setCurrentWidget(search_);
        search_->browseTeam(ref);
    });
    stack_->addWidget(title_);
    stack_->setCurrentWidget(title_);
    return true;
}

void MainWindow::openRelated(const QString& ref, const QString& poster) {
    const bool pushed = !titleRef_.isEmpty();
    if (pushed) {
        titleHistory_.append({titleRef_, titlePoster_});
    }
    // A refused navigation must not leave the push behind, or "back" would walk
    // onto the page it never left.
    if (!openTitle(ref, poster, true) && pushed) {
        titleHistory_.removeLast();
    }
}

void MainWindow::goSearch() {
    if (!titleHistory_.isEmpty()) {
        // The entry is consumed only once the page it names really opened, so a
        // refused navigation leaves "back" able to try again.
        const auto previous = titleHistory_.last();
        if (openTitle(previous.first, previous.second, true)) {
            titleHistory_.removeLast();
        }
        return;
    }
    if (!disposeTitle()) {
        return;
    }
    titleRef_.clear();
    titlePoster_.clear();
    stack_->setCurrentWidget(search_);
}

void MainWindow::goHome() {
    if (!disposeTitle()) {
        return;
    }
    titleHistory_.clear();
    titleRef_.clear();
    titlePoster_.clear();
    stack_->setCurrentWidget(search_);
    search_->returnHome();
}

bool MainWindow::disposeTitle() {
    if (title_ == nullptr) {
        return true;
    }
    // Shutdown saves the quality cache and closes every player before the widget
    // goes, so switching titles never strands a window - unless a player refuses
    // its close, in which case the page and every session in it are kept intact.
    if (!title_->shutdown()) {
        return false;
    }
    stack_->removeWidget(title_);
    title_->deleteLater();
    title_ = nullptr;
    return true;
}

}  // namespace mikai::app

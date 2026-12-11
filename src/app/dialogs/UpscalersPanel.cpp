#include "dialogs/UpscalersPanel.hpp"

#include "dialogs/settings/SettingsUi.hpp"
#include "theme/Metrics.hpp"
#include "theme/Theme.hpp"
#include "workers/Runner.hpp"

#include <backend/Cancellation.hpp>
#include <QtCore/QEvent>

#include <stdexcept>
#include <QtCore/QLocale>
#include <QtCore/QVariant>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QVBoxLayout>

namespace mikai::app {

namespace native = mplayer::native;

UpscalersPanel::UpscalersPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("upscalersPanel"));
    buildUi();
    renderRows();
}

UpscalersPanel::~UpscalersPanel() {
    alive_->store(false, std::memory_order_release);
    for (Row& row : rows_) {
        if (row.running && !row.removing && row.cancelFlag) {
            row.cancelFlag->store(true, std::memory_order_release);
        }
    }
}

void UpscalersPanel::setRunner(Runner* runner) {
    ++inventoryGeneration_;
    runner_ = runner;
}

void UpscalersPanel::setClient(backend::MikaiClient* client) {
    client_ = client;
}

void UpscalersPanel::buildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("upscalersScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("upscalersPage"));
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(theme::kSpacingSmall, theme::kSpacingMedium, theme::kSpacingSmall,
                             theme::kSpacingMedium);
    root->setSpacing(theme::kSpacingMedium);

    auto* header = new QFrame(content);
    header->setObjectName(QStringLiteral("settingsCard"));
    auto* headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(theme::kSpacingMedium, theme::kSpacingMedium,
                                     theme::kSpacingMedium, theme::kSpacingMedium);
    headerLayout->setSpacing(theme::kSpacingXs);
    titleLabel_ = new QLabel(tr("Upscale models"), header);
    titleLabel_->setObjectName(QStringLiteral("heading"));
    headerLayout->addWidget(titleLabel_);
    descriptionLabel_ = new QLabel(
        tr("Optional ONNX upscalers applied as an AnimeJaNai chain step. Nothing here is "
           "bundled: a model is downloaded only when you ask for it, then stored under the "
           "app-owned model folder. Anime4K presets do not need any of them."),
        header);
    descriptionLabel_->setProperty("textRole", QStringLiteral("muted"));
    descriptionLabel_->setWordWrap(true);
    headerLayout->addWidget(descriptionLabel_);
    countLabel_ = new QLabel(header);
    countLabel_->setObjectName(QStringLiteral("upscalersCount"));
    countLabel_->setProperty("textRole", QStringLiteral("muted"));
    headerLayout->addWidget(countLabel_);
    root->addWidget(header);

    for (const mplayer::native::UpscalerModel& model : mplayer::native::upscalerCatalog()) {
        Row row;
        row.model = model;
        auto* card = new QFrame(content);
        card->setObjectName(QStringLiteral("upscalerRow_%1").arg(model.fileName));
        card->setProperty("settingsCard", true);
        auto* cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(theme::kSpacingMedium, theme::kSpacingMedium,
                                       theme::kSpacingMedium, theme::kSpacingMedium);
        cardLayout->setSpacing(theme::kSpacingXs);

        auto* line = new QHBoxLayout();
        line->setSpacing(theme::kSpacingSmall);
        auto* name = new QLabel(model.displayName, card);
        name->setObjectName(QStringLiteral("upscalerName_%1").arg(model.fileName));
        name->setWordWrap(true);
        QFont nameFont = name->font();
        nameFont.setBold(true);
        name->setFont(nameFont);
        line->addWidget(name, 1);

        row.state = new QLabel(card);
        row.state->setObjectName(QStringLiteral("upscalerState_%1").arg(model.fileName));
        row.state->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        line->addWidget(row.state, 0);

        auto* size = new QLabel(QLocale().formattedDataSize(model.bytes), card);
        size->setObjectName(QStringLiteral("upscalerSize_%1").arg(model.fileName));
        size->setProperty("textRole", QStringLiteral("muted"));
        line->addWidget(size, 0);

        row.action = new QPushButton(card);
        row.action->setObjectName(QStringLiteral("upscalerAction_%1").arg(model.fileName));
        row.action->setAccessibleName(model.displayName);
        theme::applyActionRole(row.action, theme::ActionRole::Secondary);
        line->addWidget(row.action, 0);
        cardLayout->addLayout(line);

        const QString publisherName = model.sourceCard.section(QLatin1Char('/'), -1).toHtmlEscaped();
        const QString publisherLink = model.sourceCard.startsWith(QLatin1String("https://"))
                                          ? QStringLiteral("<a href=\"%1\">%2</a>")
                                                .arg(model.sourceCard.toHtmlEscaped(), publisherName)
                                          : publisherName;
        row.meta = new QLabel(
            tr("%1× upscale · %2 · publisher: %3")
                .arg(model.scale)
                .arg(model.precision.toHtmlEscaped(), publisherLink),
            card);
        row.meta->setObjectName(QStringLiteral("upscalerMeta_%1").arg(model.fileName));
        row.meta->setProperty("textRole", QStringLiteral("muted"));
        row.meta->setTextFormat(Qt::RichText);
        row.meta->setOpenExternalLinks(true);
        row.meta->setWordWrap(true);
        cardLayout->addWidget(row.meta);

        row.progress = new QProgressBar(card);
        row.progress->setObjectName(QStringLiteral("upscalerProgress_%1").arg(model.fileName));
        row.progress->setTextVisible(false);
        row.progress->setFixedHeight(6);
        row.progress->setRange(0, 100);
        row.progress->hide();
        cardLayout->addWidget(row.progress);

        row.status = new QLabel(card);
        row.status->setObjectName(QStringLiteral("upscalerStatus_%1").arg(model.fileName));
        row.status->setProperty("textRole", QStringLiteral("muted"));
        row.status->setWordWrap(true);
        row.status->hide();
        cardLayout->addWidget(row.status);

        const QString id = model.fileName;
        connect(row.action, &QPushButton::clicked, this, [this, id] {
            for (Row& candidate : rows_) {
                if (candidate.model.fileName != id) continue;
                if (candidate.running) {
                    if (!candidate.removing && candidate.cancelFlag) {
                        candidate.cancelFlag->store(true, std::memory_order_release);
                        candidate.action->setEnabled(false);
                        candidate.action->setText(tr("Cancelling…"));
                        setRowStatus(candidate, tr("Cancelling download…"), false);
                    }
                    return;
                }
                if (!candidate.installation) return;
                if (candidate.installation->state == native::UpscalerState::Absent)
                    startDownload(candidate);
                else
                    startRemoval(candidate);
                return;
            }
        });
        rows_.append(row);
        root->addWidget(card);
    }

    noteLabel_ = new QLabel(
        tr("The publisher's model card is the licence record for these bytes; this project "
           "does not redistribute them. Downloaded graphs stay on this machine."),
        content);
    noteLabel_->setProperty("textRole", QStringLiteral("muted"));
    noteLabel_->setWordWrap(true);
    root->addWidget(noteLabel_);
    root->addStretch();
    scroll->setWidget(content);
    outer->addWidget(scroll);
}

void UpscalersPanel::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
}

void UpscalersPanel::retranslateUi() {
    if (titleLabel_ != nullptr) titleLabel_->setText(tr("Upscale models"));
    if (descriptionLabel_ != nullptr) {
        descriptionLabel_->setText(
            tr("Optional ONNX upscalers applied as an AnimeJaNai chain step. Nothing here is "
               "bundled: a model is downloaded only when you ask for it, then stored under the "
               "app-owned model folder. Anime4K presets do not need any of them."));
    }
    if (noteLabel_ != nullptr) {
        noteLabel_->setText(
            tr("The publisher's model card is the licence record for these bytes; this project "
               "does not redistribute them. Downloaded graphs stay on this machine."));
    }
    for (Row& row : rows_) {
        if (row.meta != nullptr) {
            const QString publisherName =
                row.model.sourceCard.section(QLatin1Char('/'), -1).toHtmlEscaped();
            const QString publisherLink =
                row.model.sourceCard.startsWith(QLatin1String("https://"))
                    ? QStringLiteral("<a href=\"%1\">%2</a>")
                          .arg(row.model.sourceCard.toHtmlEscaped(), publisherName)
                    : publisherName;
            row.meta->setText(
                tr("%1× upscale · %2 · publisher: %3")
                    .arg(row.model.scale)
                    .arg(row.model.precision.toHtmlEscaped(), publisherLink));
        }
    }
    renderRows();
}

void UpscalersPanel::refresh() {
    if (!runner_) return;
    const quint64 generation = ++inventoryGeneration_;
    runner_->runTransfer(
        [] {
            QVariantMap result;
            for (const auto& model : native::upscalerCatalog()) {
                if (backend::WorkCancellationScope::cancellationRequested()) break;
                result.insert(model.fileName, QVariant::fromValue(native::verifyInstalledUpscaler(model)));
            }
            return result;
        },
        [this, alive = alive_, generation](const QVariant& value) {
            if (!alive->load() || inventoryGeneration_ != generation) return;
            const QVariantMap inventory = value.toMap();
            for (Row& row : rows_) {
                if (!row.running)
                    row.installation = inventory.value(row.model.fileName).value<native::UpscalerInstallation>();
            }
            renderRows();
        },
        [this, alive = alive_, generation](const backend::Failure& failure) {
            if (!alive->load() || inventoryGeneration_ != generation) return;
            for (Row& row : rows_) {
                if (!row.running) setRowStatus(row, failure.message, true);
            }
        });
}

void UpscalersPanel::renderRows() {
    int verified = 0;
    for (Row& row : rows_) {
        renderRow(row);
        if (row.installation && row.installation->state == native::UpscalerState::Verified)
            ++verified;
    }
    countLabel_->setText(tr("%1 of %2 models verified").arg(verified).arg(rows_.size()));
}

bool UpscalersPanel::busy() const {
    for (const Row& row : rows_) {
        if (row.running) return true;
    }
    return false;
}

QStringList UpscalersPanel::rowIds() const {
    QStringList ids;
    for (const Row& row : rows_) ids.append(row.model.fileName);
    return ids;
}

void UpscalersPanel::renderRow(Row& row) {
    const bool verified = row.installation && row.installation->state == native::UpscalerState::Verified;
    const bool invalid = row.installation && row.installation->state == native::UpscalerState::Invalid;
    row.state->setText(!row.installation ? tr("Checking…")
                      : verified ? tr("verified") : invalid ? tr("invalid") : tr("not installed"));
    row.state->setProperty("textRole", invalid ? QStringLiteral("danger")
                                               : verified ? QString() : QStringLiteral("muted"));
    row.state->style()->unpolish(row.state);
    row.state->style()->polish(row.state);
    if (row.running) return;

    row.action->setText(invalid ? tr("Remove invalid files")
                               : verified ? tr("Remove") : tr("Download"));
    row.action->setEnabled(row.installation.has_value());
    theme::applyActionRole(row.action, (verified || invalid) ? theme::ActionRole::Secondary
                                                            : theme::ActionRole::Primary);
    const QString detail = invalid
        ? tr("%1 Remove the invalid files, then download the model again.").arg(row.installation->reason)
        : QString();
    row.state->setToolTip(detail);
    row.action->setToolTip(detail);
}

void UpscalersPanel::setRowStatus(Row& row, const QString& text, bool failure) {
    if (row.status == nullptr) return;
    row.status->setText(text);
    row.status->setProperty("textRole", failure ? QStringLiteral("danger") : QStringLiteral("muted"));
    row.status->style()->unpolish(row.status);
    row.status->style()->polish(row.status);
    row.status->setVisible(!text.isEmpty());
}

void UpscalersPanel::startDownload(Row& row) {
    if (runner_ == nullptr || client_ == nullptr) {
        setRowStatus(row, tr("A download needs the backend client and a worker pool."), true);
        return;
    }
    row.running = true;
    row.removing = false;
    row.cancelFlag = std::make_shared<std::atomic_bool>(false);
    row.action->setEnabled(true);
    row.action->setText(tr("Cancel"));
    theme::applyActionRole(row.action, theme::ActionRole::Secondary);
    row.progress->setRange(0, 0);
    row.progress->show();
    setRowStatus(row, tr("Contacting the publisher…"), false);

    const mplayer::native::UpscalerModel model = row.model;
    const auto cancelFlag = row.cancelFlag;
    const auto post = runner_->post();
    runner_->runTransfer(
        [model, cancelFlag, post, this, alive = alive_]() -> QVariant {
            backend::WorkCancellationScope scope(cancelFlag.get());
            QString reason;
            const QString registered = native::acquireUpscaler(
                model, [post, this, alive, cancelFlag, fileName = model.fileName]
                    (native::UpscalerTransferStage stage, qint64, qint64) {
                    if (stage != native::UpscalerTransferStage::Joining) return;
                    post([this, alive, cancelFlag, fileName] {
                        if (!alive->load() || cancelFlag->load()) return;
                        if (Row* target = rowByFileName(fileName); target && target->cancelFlag == cancelFlag)
                            setRowStatus(*target, tr("Waiting for the shared download…"), false);
                    });
                }, &reason);
            if (registered.isEmpty()) throw std::runtime_error(reason.toStdString());
            return registered;
        },
        [this, alive = alive_, fileName = row.model.fileName](const QVariant& result) {
            if (!alive->load(std::memory_order_acquire)) return;
            if (Row* target = rowByFileName(fileName)) {
                target->running = false;
                target->cancelFlag.reset();
                target->progress->hide();
                target->installation = native::UpscalerInstallation{
                    native::UpscalerState::Verified, {}, result.toString()};
                setRowStatus(*target, tr("Installed."), false);
            }
            renderRows();
            refresh();
            emit modelsChanged();
        },
        [this, alive = alive_, fileName = row.model.fileName](const backend::Failure& failure) {
            if (!alive->load(std::memory_order_acquire)) return;
            if (Row* target = rowByFileName(fileName)) {
                target->running = false;
                target->cancelFlag.reset();
                target->progress->hide();
                setRowStatus(*target, failure.message, true);
                renderRow(*target);
            }
            refresh();
        });
}

void UpscalersPanel::startRemoval(Row& row) {
    if (runner_ == nullptr) {
        setRowStatus(row, tr("Removing needs a worker pool."), true);
        return;
    }
    row.running = true;
    row.removing = true;
    row.action->setEnabled(false);
    row.action->setText(tr("Removing…"));
    setRowStatus(row, tr("Removing the stored graph…"), false);
    const mplayer::native::UpscalerModel model = row.model;
    const bool invalid = row.installation->state == native::UpscalerState::Invalid;
    runner_->runTransfer(
        [model, invalid]() -> QVariant {
            QString reason;
            const bool removed = invalid ? native::discardInvalidUpscaler(model, &reason)
                                         : native::removeInstalledUpscaler(model, &reason);
            if (!removed) {
                throw std::runtime_error(reason.isEmpty() ? "not installed" : reason.toStdString());
            }
            return QVariant();
        },
        [this, alive = alive_, fileName = row.model.fileName](const QVariant&) {
            if (!alive->load(std::memory_order_acquire)) return;
            if (Row* target = rowByFileName(fileName)) {
                target->running = false;
                target->removing = false;
                target->installation = native::UpscalerInstallation{};
                setRowStatus(*target, QString(), false);
            }
            renderRows();
            refresh();
            emit modelsChanged();
        },
        [this, alive = alive_, fileName = row.model.fileName](const backend::Failure& failure) {
            if (!alive->load(std::memory_order_acquire)) return;
            if (Row* target = rowByFileName(fileName)) {
                target->running = false;
                target->removing = false;
                setRowStatus(*target, failure.message, true);
                renderRow(*target);
            }
            refresh();
        });
}

UpscalersPanel::Row* UpscalersPanel::rowByFileName(const QString& fileName) {
    for (Row& row : rows_) {
        if (row.model.fileName == fileName) return &row;
    }
    return nullptr;
}

}  // namespace mikai::app

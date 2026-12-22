#pragma once

#include "CastPreparation.hpp"
#include "LanMediaSession.hpp"
#include <QDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <functional>
#include <memory>
#include <optional>

class QButtonGroup;
class QComboBox;
class QProgressBar;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QTemporaryDir;
class QWindow;

namespace mplayer::cast {

class VlcReceiver;

class CastDialog final : public QDialog {
    Q_OBJECT
public:
    CastDialog(Source source, QWindow* owner, std::function<std::optional<double>()> currentPosition = {},
               std::function<std::optional<int>()> currentAudioTrack = {});
    ~CastDialog() override;

    // GUI-thread shutdown gate: cancellation is asynchronous and stays pending
    // until every preparation thread has finished and reaped its child tools.
    static void cancelPendingPreparations();
    static bool hasPendingPreparations();

signals:
    void receiverStarted();

private:
    struct Preparation;

    void buildUi();
    void applyAppearance();
    void startShare();
    void loadReceiver();
    void loadAppleTv();
    void publishMedia(const QString& path);
    void stopShare();
    void updateQr(const QString& url);
    void updateControls();
    void scan();
    void installCastSupport();
    void startSender();
    void send(const QJsonObject& command);
    void readSender();
    void acceptEvent(const QJsonObject& event);
    void stopSender();
    QString python() const;

    Source source_;
    std::function<std::optional<double>()> currentPosition_;
    std::function<std::optional<int>()> currentAudioTrack_;
    LanMediaSession lan_;
    std::shared_ptr<QTemporaryDir> currentFiles_;
    std::shared_ptr<Preparation> preparation_;

    QButtonGroup* destinations_;
    QWidget* receiverPanel_;
    QWidget* ipadPanel_;
    QWidget* applePanel_;
    QLineEdit* appleAddress_;
    QWidget* linkPanel_;
    QWidget* transport_;
    QPushButton* options_;
    QLabel* playbackTime_;
    QProgressBar* progress_;
    QComboBox* interfaces_;
    QComboBox* mode_;
    QPushButton* prepare_;
    QPushButton* stop_;
    QLabel* status_;
    QLineEdit* page_;
    QPushButton* copy_;
    QLabel* qr_;
    QComboBox* devices_;
    QPushButton* scan_;
    QPushButton* installSupport_;
    QPushButton* playPause_;
    QSlider* seek_;
    QLabel* castStatus_;

    QProcess* sender_ = nullptr;
    QProcess setup_;
    QProcess qrProcess_;
    QTimer refresh_;
    QByteArray senderBuffer_;
    QJsonArray knownDevices_;
    QString rememberedDeviceId_;
    QString partialEnvironment_;
    QString qrUrl_;
    bool settingUp_ = false;
    bool senderReady_ = false;
    bool loading_ = false;
    bool casting_ = false;
    bool applePlaying_ = false;
#ifdef MIKAI_CAST_VLC_WEBSOCKETS
    VlcReceiver* vlc_ = nullptr;
#endif
    bool playing_ = false;
    bool closing_ = false;
    bool preparationFailed_ = false;
    bool loadFailed_ = false;
    VideoMode preparedMode_ = VideoMode::OriginalMp4;
    QString preparedInterface_;
    int preparedAudioTrack_ = -1;
};

} // namespace mplayer::cast

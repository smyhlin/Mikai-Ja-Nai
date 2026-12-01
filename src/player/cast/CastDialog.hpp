#pragma once

#include "CastPreparation.hpp"
#include "LanMediaSession.hpp"
#include <QDialog>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QTemporaryDir;
class QWindow;

namespace mplayer::cast {

class CastDialog final : public QDialog {
    Q_OBJECT
public:
    CastDialog(Source source, QWindow* owner);
    ~CastDialog() override;

signals:
    void chromecastStarted();

private:
    struct Preparation;

    void startShare();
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
    LanMediaSession lan_;
    std::shared_ptr<QTemporaryDir> currentFiles_;
    std::shared_ptr<Preparation> preparation_;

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
    QPushButton* load_;
    QPushButton* playPause_;
    QPushButton* stopCast_;
    QSlider* seek_;
    QLabel* castStatus_;

    QProcess sender_;
    QProcess setup_;
    QProcess qrProcess_;
    QTimer refresh_;
    QByteArray senderBuffer_;
    QString partialEnvironment_;
    bool settingUp_ = false;
    bool senderReady_ = false;
    bool loading_ = false;
    bool casting_ = false;
    bool playing_ = false;
    bool closing_ = false;
};

} // namespace mplayer::cast

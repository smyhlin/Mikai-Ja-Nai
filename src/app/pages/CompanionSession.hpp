#pragma once

#include "workers/Runner.hpp"
#include <player/cast/LanMediaSession.hpp>

#include <QDeadlineTimer>
#include <QDialog>
#include <QHash>
#include <QJsonObject>
#include <functional>
#include <QProcess>
#include <QTimer>
#include <memory>
#include <mutex>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QShowEvent;
class QTcpSocket;
class QUrlQuery;

namespace mikai::backend {
class MikaiClient;
}

namespace mikai::app {

/// One opt-in LAN catalogue session owned by the desktop application.
class CompanionSession final : public QDialog {
    Q_OBJECT

public:
    CompanionSession(backend::MikaiClient& client, QWidget* parent);
    ~CompanionSession() override;

    /// Both providers run only on the GUI thread. The owner outlives this dialog.
    void setDesktopBridge(std::function<QJsonObject()> snapshot,
                          std::function<bool(const QJsonObject&)> action);

Q_SIGNALS:
    void recentTitleLoaded(const QString& ref, const QString& title, const QString& poster);
    void watchHistoryChanged(const QString& ref);
    void recentTitlesChanged();
    void favouriteTeamsChanged(const QString& ref);

private:
    struct Playback;

    void start();
    void stop();
    void showQr(const QString& url);
    void refreshDialogGeometry();
    void showEvent(QShowEvent* event) override;
    void readRequest(QTcpSocket* socket);
    void dispatch(QTcpSocket* socket, const QByteArray& route, const QUrlQuery& query,
                  const QByteArray& body);
    void browse(QTcpSocket* socket, const QByteArray& route, const QUrlQuery& query,
                const QByteArray& body);
    void historyAction(QTcpSocket* socket, const QByteArray& body);
    void urlHistoryAction(QTcpSocket* socket, const QByteArray& body);
    void favouriteAction(QTcpSocket* socket, const QByteArray& body);
    QJsonObject desktopSnapshot() const;
    void capabilities(QTcpSocket* socket);
    void play(QTcpSocket* socket, const QUrlQuery& query, const QByteArray& body);
    void publish(const QString& path);
    void stopPlayback();
    QJsonObject activePlaybackSnapshot() const;
    void stopActivePlayback(QTcpSocket* socket, const QByteArray& body);
    void pruneStoppedRequests();

    std::function<QJsonObject()> desktopSnapshot_;
    std::function<bool(const QJsonObject&)> desktopAction_;
    backend::MikaiClient& client_;
    std::unique_ptr<Runner> runner_;
    QTcpServer server_;
    mplayer::cast::LanMediaSession media_;
    QTimer poll_;
    QProcess qrProcess_;
    QString qrUrl_;
    QByteArray route_;
    std::shared_ptr<Playback> playback_;
    std::shared_ptr<std::mutex> producerGate_ = std::make_shared<std::mutex>();
    QHash<QString, QString> favouriteRefs_;
    QHash<QString, QDeadlineTimer> stoppedRequests_;
    QHash<QString, QDeadlineTimer> stoppedRecoveries_;
    int catalogueRequests_ = 0;
    int playbackRequests_ = 0;
    QComboBox* interfaces_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* qr_ = nullptr;
    QScrollArea* content_ = nullptr;
    QLineEdit* link_ = nullptr;
    QPushButton* toggle_ = nullptr;
    QPushButton* copy_ = nullptr;
};

} // namespace mikai::app

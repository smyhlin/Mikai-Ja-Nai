#pragma once

#include "workers/Runner.hpp"
#include <player/cast/LanMediaSession.hpp>

#include <QDeadlineTimer>
#include <QDialog>
#include <QHash>
#include <QProcess>
#include <QTimer>
#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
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

private:
    struct Playback;

    void start();
    void stop();
    void showQr(const QString& url);
    void readRequest(QTcpSocket* socket);
    void dispatch(QTcpSocket* socket, const QByteArray& route, const QUrlQuery& query,
                  const QByteArray& body);
    void browse(QTcpSocket* socket, const QByteArray& route, const QString& input, int page);
    void capabilities(QTcpSocket* socket);
    void play(QTcpSocket* socket, const QUrlQuery& query, const QByteArray& body);
    void publish(const QString& path);
    void stopPlayback();
    void pruneStoppedRequests();

    backend::MikaiClient& client_;
    std::unique_ptr<Runner> runner_;
    QTcpServer server_;
    mplayer::cast::LanMediaSession media_;
    QTimer poll_;
    QProcess qrProcess_;
    QString qrUrl_;
    QByteArray route_;
    std::shared_ptr<Playback> playback_;
    QHash<QString, QDeadlineTimer> stoppedRequests_;
    int catalogueRequests_ = 0;
    int playbackRequests_ = 0;
    QComboBox* interfaces_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* qr_ = nullptr;
    QLineEdit* link_ = nullptr;
    QPushButton* toggle_ = nullptr;
    QPushButton* copy_ = nullptr;
};

} // namespace mikai::app

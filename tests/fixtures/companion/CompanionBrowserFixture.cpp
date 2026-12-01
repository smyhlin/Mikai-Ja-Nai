// Offline browser fixture. Run through mikai_test_launcher, never beside an
// installed native store. Its control file is local-only, not an HTTP route.
#include "pages/CompanionSession.hpp"
#include "workers/Runner.hpp"
#include <backend/MikaiClient.hpp>

#include <QApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>
#include <memory>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("MikaiBrowserFixture"));
    app.setApplicationName(QStringLiteral("MikaiBrowserFixture"));
    if (argc != 4) return 2;
    const QUrl upstream(QString::fromLocal8Bit(argv[1]));
    if (upstream.scheme() != QLatin1String("http") ||
        upstream.host() != QLatin1String("127.0.0.1")) return 2;
    const QString reportPath = QString::fromLocal8Bit(argv[2]);
    const QString controlPath = QString::fromLocal8Bit(argv[3]);
    mikai::backend::MikaiClient client(QStringLiteral("offline-fixture"), upstream.toString());
    auto session = std::make_unique<mikai::app::CompanionSession>(client, nullptr);
    auto* toggle = session->findChild<QPushButton*>(QStringLiteral("companionToggle"));
    auto* link = session->findChild<QLineEdit*>(QStringLiteral("companionLink"));
    if (!toggle || !link) return 3;
    int generation = 0;
    const auto report = [&] {
        QSaveFile file(reportPath);
        if (!file.open(QIODevice::WriteOnly)) return false;
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("url"), link->text()},
            {QStringLiteral("generation"), ++generation}}).toJson(QJsonDocument::Compact));
        return file.commit();
    };
    toggle->click();
    if (link->text().isEmpty()) return 77; // No eligible private IPv4 interface.
    if (!report()) return 3;

    bool shuttingDown = false;
    const auto shutdown = [&](int exitCode = 0) {
        if (shuttingDown) return;
        shuttingDown = true;
        session.reset(); // Revoke routes and cancel before retiring the client.
        mikai::app::Runner::shutdownAll([&app, exitCode] { app.exit(exitCode); });
    };
    QTimer commands;
    QObject::connect(&commands, &QTimer::timeout, &app, [&] {
        if (shuttingDown) return;
        QFile file(controlPath);
        if (!file.open(QIODevice::ReadOnly)) return;
        const auto command = file.readAll().trimmed();
        file.close();
        QFile::remove(controlPath);
        if (command == "quit") {
            shutdown();
        } else if (command == "restart") {
            toggle->click();
            toggle->click();
            if (!report()) shutdown(3);
        } else if (command == "stop") {
            toggle->click();
            if (!report()) shutdown(3);
        }
    });
    commands.start(50);
    // The external isolated launcher enforces the hard process-tree deadline.
    QTimer::singleShot(4 * 60 * 1000 + 30 * 1000, &app, [&] { shutdown(4); });
    return app.exec();
}

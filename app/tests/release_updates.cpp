// SPDX-License-Identifier: GPL-3.0-only
#include "ReleaseUpdates.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <stdexcept>

static void check(bool passed, const char *description) {
    if (!passed) throw std::runtime_error(description);
}

static QJsonObject release(QString version, bool preview = false, QString platform = "android-arm64-v8a",
                           QString auth = "entra", QString ext = "apk") {
    const auto tag = "v" + version;
    const auto file = "LEM-" + version + "-" + platform + "-" + auth + "." + ext;
    const auto url = "https://github.com/Rodrigo-Amaral-Lem/Lem-App/releases/download/" + tag + "/" + file;
    QJsonObject asset{{"name", file}, {"browser_download_url", url}, {"state", "uploaded"}};
    return {{"tag_name", tag}, {"draft", false}, {"prerelease", preview}, {"body", "Âmbito · English"},
            {"assets", QJsonArray{asset}}};
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    app.setApplicationVersion("1.0.0");
    const QStringList ordered{"1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-beta",
                              "1.0.0-beta.2", "1.0.0-beta.11", "1.0.0-rc.1", "1.0.0"};
    for (int i = 1; i < ordered.size(); ++i)
        check(ReleaseVersion::parse(ordered[i-1])->compare(*ReleaseVersion::parse(ordered[i])) < 0, "SemVer precedence");
    for (const auto &bad : {"1", "01.2.3", "1.2.3-rc.01", "1.2.3-", "1.2.3+meta."})
        check(!ReleaseVersion::parse(bad), "invalid SemVer");
    check(ReleaseVersion::parse("1.0.0")->compare(*ReleaseVersion::parse("1.0.0+build.2")) == 0, "metadata");

    QTcpServer server;
    check(server.listen(QHostAddress::LocalHost, qEnvironmentVariableIntValue("LEM_RELEASE_TEST_PORT")), "listen");
    const QUrl feed(QString("http://127.0.0.1:%1/releases").arg(server.serverPort()));
    QTemporaryDir tmp;
    const auto settingsFile = tmp.filePath("release.ini");
    auto draft = release("8.0.0");
    draft["draft"] = true;
    auto wrongUrl = release("8.1.0");
    auto badAsset = wrongUrl["assets"].toArray().first().toObject();
    badAsset["browser_download_url"] = "https://example.org/download";
    wrongUrl["assets"] = QJsonArray{badAsset};
    QJsonArray catalogue{release("1.0.0"), release("0.9.9"), release("1.1.0"), release("1.2.0-rc.2", true),
                         release("1.2.0-rc.10", true), draft, wrongUrl, release("9.0.0", false, "android-x86_64"),
                         release("9.1.0", false, "android-arm64-v8a", "legacy"),
                         release("7.0.0", false, "windows-x86_64", "legacy", "exe")};
    bool offline = false;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        auto *socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
            auto request = socket->peek(socket->bytesAvailable());
            if (!request.contains("\r\n\r\n")) return;
            check(!request.toLower().contains("authorization:") && !request.toLower().contains("cookie:"), "anonymous request");
            socket->readAll();
            auto body = QJsonDocument(catalogue).toJson();
            socket->write(offline ? "HTTP/1.1 503 Unavailable\r\n" : "HTTP/1.1 200 OK\r\n");
            socket->write("Connection: close\r\nContent-Type: application/json\r\n\r\n" + body);
            socket->disconnectFromHost();
        });
        QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    });
    const auto refresh = [&offline](ReleaseUpdates &updates) {
        QEventLoop loop;
        QObject::connect(&updates, &ReleaseUpdates::changed, &loop, &QEventLoop::quit);
        QTimer::singleShot(3000, &loop, &QEventLoop::quit);
        updates.refresh();
        check(updates.checking(), "manual check indicates progress");
        loop.exec();
        check(!updates.checking() && updates.lastCheckSucceeded() == !offline, "manual check result");
    };

    {
        ReleaseUpdates updates(settingsFile, "android-arm64-v8a.apk", "entra", feed);
        refresh(updates);
        check(!updates.includePre() && updates.notice()["version"] == "1.1.0" && updates.due(), "stable first notice");
        updates.shown();
        check(!updates.due(), "same day");
        updates.setWeekly(false);
        updates.setIncludePre(true);
        check(updates.notice()["version"] == "1.2.0-rc.10" && updates.due(), "numeric prerelease, first despite opt-out");
        updates.shown();
    }
    ReleaseUpdates updates(settingsFile, "android-arm64-v8a.apk", "entra", feed);
    refresh(updates);
    check(updates.includePre() && !updates.weekly() && !updates.due(), "restart");
    QSettings stored(settingsFile, QSettings::IniFormat);
    auto age = [&](qint64 seconds) {
        for (const auto &key : stored.allKeys())
            if (key.startsWith("shown/")) stored.setValue(key, QDateTime::currentSecsSinceEpoch() - seconds);
        stored.sync();
    };
    age(8*86400);
    check(!updates.due(), "weekly disabled");
    updates.setWeekly(true);
    age(7*86400-60);
    check(!updates.due(), "under seven days");
    age(7*86400);
    check(updates.due(), "seven days elapsed");
    updates.shown();

    auto flaggedPreview = release("1.2.0", true);
    flaggedPreview["body"] = "Historical preview";
    catalogue.append(flaggedPreview);
    catalogue.append(release("1.2.0"));
    refresh(updates);
    check(updates.notice()["version"] == "1.2.0" && updates.due() && updates.notice()["notes"] == "Âmbito · English",
          "final succeeds both its rc and a preview with a stable-looking tag");
    updates.shown();
    app.setApplicationVersion("1.2.0-rc.10");
    check(updates.notice()["version"] == "1.2.0", "installed RC upgrades to its final");
    app.setApplicationVersion("1.2.0");
    check(!updates.notice().contains("version"), "installed final cannot downgrade to its RC");
    app.setApplicationVersion("1.0.0");
    updates.setPolicy({{"checked", true}, {"minimum_version","1.2.0"}, {"latest_version","1.3.0"}}, "test-server");
    check(updates.due() && updates.notice()["required"].toBool() && !updates.notice()["url"].toString().isEmpty(), "new minimum");
    updates.shown();
    offline = true;
    refresh(updates);
    check(updates.notice()["required"].toBool() && !updates.notice().contains("url") && !updates.due(), "offline and known minimum");
    offline = false;
    catalogue.removeLast();
    catalogue.removeLast();
    refresh(updates);
    check(!updates.notice().contains("url") && updates.notice()["notes"].toString().contains("canal"), "no eligible compatible file");

    ReleaseUpdates desktop(tmp.filePath("windows.ini"), "windows-x86_64.exe", "legacy", feed);
    refresh(desktop);
    check(desktop.notice()["url"].toString().endsWith("LEM-7.0.0-windows-x86_64-legacy.exe"), "desktop variant");
    catalogue.append(release("2.0.0", false, "linux-x86_64", "entra", "tar.gz"));
    catalogue.append(release("3.0.0", false, "macos-arm64", "legacy", "dmg"));
    for (const auto &platform : {QString("linux-x86_64.tar.gz"), QString("macos-arm64.dmg")}) {
        const auto auth = platform.startsWith("linux") ? "entra" : "legacy";
        ReleaseUpdates native(tmp.filePath(platform), platform, auth, feed);
        refresh(native);
        check(native.notice()["url"].toString().endsWith(platform.section('.',0,0) + "-" + auth + "." + platform.section('.',1)),
              "native package extension and architecture");
    }
    app.setApplicationVersion("8.0.0");
    check(!desktop.due() && !desktop.notice().contains("url"), "no downgrade");
    qInfo("Release selection, server bounds, persistence, offline and reminder tests passed");
}

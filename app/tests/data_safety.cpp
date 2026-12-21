// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

#include "Lem.h"
#include "SessionStore.h"
#include <QSettings>
#include "ReportBundle.h"
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QFile>
#include <QDir>
#include <QImage>
#include <QBuffer>
#include <QCryptographicHash>
#include <QDebug>
#include <QJsonDocument>
#include <QFileInfo>
#include <QSaveFile>
#include <QTcpServer>
#include <QTcpSocket>
#include <QNetworkProxy>
#include <QNetworkInformation>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            qCritical() << "FAIL" << __LINE__ << #condition;                                       \
            return false;                                                                          \
        }                                                                                          \
    } while (false)

namespace {
void reply(QTcpSocket *socket, const QByteArray &status, const QJsonObject &value) {
    const auto body = QJsonDocument(value).toJson(QJsonDocument::Compact);
    socket->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nContent-Length: " +
                  QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
    socket->disconnectFromHost();
}

void readRequests(QTcpServer &server, const std::function<void(QTcpSocket *, QByteArray)> &handler) {
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&server, handler] {
        auto socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        QObject::connect(socket, &QTcpSocket::readyRead, socket,
                         [socket, handler, request = QByteArray{}, received = false]() mutable {
            if (received) return;
            request += socket->readAll();
            const auto end = request.indexOf("\r\n\r\n");
            if (end < 0) return;
            int length = 0;
            for (const auto &header : request.left(end).split('\n'))
                if (header.toLower().startsWith("content-length:"))
                    length = header.mid(15).trimmed().toInt();
            if (request.size() < end + 4 + length) return;
            received = true;
            handler(socket, request);
        });
    });
}

bool await(const std::function<bool()> &ready) {
    QElapsedTimer timer;
    timer.start();
    while (!ready() && timer.elapsed() < 5000)
        QCoreApplication::processEvents();
    return ready();
}

bool fillRequiredAnswers(Lem &client, const QJsonObject &draft) {
    for (auto section : draft["template"].toObject()["sections"].toArray()) {
        for (auto entry : section.toObject()["items"].toArray()) {
            const auto item = entry.toObject();
            const auto id = item["id"].toString();
            if (item["optional"].toBool() || id == "FIN.02") continue;
            client.answer(id, "NA", QStringLiteral("Não aplicável / fixture"));
        }
    }
    QImage signature(40, 30, QImage::Format_RGB32);
    signature.fill(Qt::black);
    QByteArray png;
    QBuffer buffer(&png);
    return buffer.open(QIODevice::WriteOnly) && signature.save(&buffer, "PNG") &&
           client.saveSignature("FIN.02", "data:image/png;base64," + QString::fromLatin1(png.toBase64()));
}
}

struct LemReviewTest {
#ifdef Q_OS_WIN
    static bool lockedSession(const QString &root) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root);
        QCoreApplication::setOrganizationName("Lem-Test");
        QCoreApplication::setApplicationName("Lem-Session-Restore");
        for (const QString mode : {"switch", "logout", "wrong-mode", "wrong-user",
                                    "wrong-server", "wrong-token", "revoked", "resume", "sync"}) {
            const auto dir = root + "/" + mode;
            const auto sealed = dir + "/.session.dat";
            const auto unavailable = dir + "/unavailable";
            {
                Lem first(dir);
                first.demo();
                first.m_server = "http://127.0.0.1:1";
                first.m_token = "test-stored-session";
                QSettings settings;
                ServerSettings::save(settings, first.m_server);
                CHECK(first.saveSession());
                if (mode.startsWith("wrong-")) {
                    auto other = QJsonDocument::fromJson(SessionStore::load(dir)).object();
                    if (mode == "wrong-mode") other["auth_mode"] = first.entraAuth() ? "legacy" : "entra";
                    if (mode == "wrong-user") other["user_id"] = "different-user";
                    if (mode == "wrong-server") other["server"] = "http://127.0.0.1:2";
                    if (mode == "wrong-token") other["token"] = "unmatched";
                    CHECK(SessionStore::save(dir, QJsonDocument(other).toJson()));
                }
            }
            // Simulate an unavailable store without changing the saved identity.
            CHECK(QFile::rename(sealed, unavailable));
            Lem client(dir);
            CHECK(!client.authenticated() && !client.sessionPending());
            if (mode == "switch") {
                client.setServer("http://127.0.0.1:2");
                client.setServer("http://127.0.0.1:1");
            }
            if (mode == "logout")
                CHECK(client.logout());
            if (mode == "revoked")
                CHECK(client.saveLastUser());
            CHECK(QFile::rename(unavailable, sealed));
            if (mode == "sync")
                client.sync();
            else
                qGuiApp->applicationStateChanged(Qt::ApplicationActive);
            const bool recover = mode == "sync" || mode == "resume";
            CHECK(!client.authenticated() && client.sessionPending() == recover);
            Lem reopened(dir);
            CHECK(!reopened.authenticated() && reopened.sessionPending() == recover);
        }
        return true;
    }
#endif


    static bool manualSyncOnRestore(const QString &root) {
        for (const auto &mode : {"send", "edit", "expired", "logout", "auto", "validating", "overlap", "resume"})
            CHECK(restoreDeferredPhoto(root + "/" + mode, mode));
        return true;
    }

    static bool restoreDeferredPhoto(const QString &root, const QString &mode) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        const auto url = QString("http://127.0.0.1:%1").arg(server.serverPort());
        const auto note = QStringLiteral("Ligação Âncora / Field inspection");
        QJsonObject user, draft;
        QByteArray bytes;
        {
            Lem first(root);
            first.demo();
            first.m_server = url;
            first.m_autoSync.stop();
            user = first.m_user;
            first.answer("FIN.03", "", note);
            QImage image(24, 24, QImage::Format_RGB32);
            image.fill(Qt::cyan);
            const auto path = root + "/unsent.png";
            CHECK(image.save(path));
            first.attach("EST.01", QUrl::fromLocalFile(path));
            CHECK(await([&] { return !first.attachingFiles(); }));
            CHECK(first.flushEdits());
            draft = first.m_current;
            CHECK(draft["_defer_photo_sync"].toBool());
            bytes = read(path);
            CHECK(!bytes.isEmpty());
            CHECK(first.persist());
        }
        Lem restored(root);
        restored.m_server = url;
        restored.m_user = user;
        restored.loadUser();
        restored.m_pendingSessionToken = "test-restored";
        const auto id = draft["id"].toString();
        CHECK(restored.m_reports.value(id).toObject()["_defer_photo_sync"].toBool());
        const auto photo = draft["photos"].toArray().first().toObject();
        const auto digest = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        int checks = 0, saves = 0, uploads = 0;
        bool unauthorized = false;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
            if (request.startsWith("GET /api/client-compatibility")) {
                reply(socket, "503 Service Unavailable", {});
                return;
            }
            if (!request.toLower().contains("authorization: bearer test-restored"))
                unauthorized = true;
            if (request.startsWith("GET /api/contracts ")) {
                if (++checks == 1) {
                    reply(socket, "503 Service Unavailable", {});
                } else if (checks == 2 && mode == "expired") {
                    reply(socket, "401 Unauthorized", {});
                } else {
                    socket->write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n[]");
                    socket->disconnectFromHost();
                }
            } else if (request.startsWith("GET /api/reports/")) {
                reply(socket, "200 OK", {{"exists", false}});
            } else if (request.startsWith("PUT ") && request.contains("/photos/")) {
                if (request.contains(bytes)) ++uploads;
                reply(socket, "200 OK", {{"id", photo["id"]}, {"digest", digest}, {"checkpoint", "EST.01"}});
            } else if (request.startsWith("PUT /api/reports/")) {
                const auto body = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object();
                if (body["payload"].toObject()["answers"].toObject()["FIN.03"].toObject()["notes"] == note)
                    ++saves;
                auto remote = draft;
                remote["photos"] = QJsonArray{};
                remote["revision"] = 1;
                reply(socket, "200 OK", remote);
            } else {
                reply(socket, "503 Service Unavailable", {});
            }
        });
        // The saved session is still pending when the technician presses Sync.
        restored.refresh();
        CHECK(await([&] { return !restored.m_refreshing && checks == 1; }));
        CHECK(restored.sessionPending() && !restored.authenticated());
        CHECK(uploads == 0 && saves == 0);
        if (mode == "overlap") {
            // Already signed in, the user requests Sync while a catalogue refresh runs.
            restored.m_token = std::exchange(restored.m_pendingSessionToken, {});
            restored.refresh();
            CHECK(restored.backgroundTransferActive());
        }
        if (mode == "resume") {
            CHECK(restored.releasePhotoSync(id));
            restored.refresh();
            CHECK(restored.needsTransferService() && !restored.authenticated());
        }
        if (mode == "auto" || mode == "validating")
            restored.refresh();
        bool protectedDuringValidation = false;
        QObject observer;
        QObject::connect(&restored, &Lem::changed, &observer, [&] {
            if (restored.sessionPending() && restored.needsTransferService())
                protectedDuringValidation = true;
        });
        if (mode != "auto" && mode != "resume")
            restored.sync();
        if (mode == "validating")
            CHECK(protectedDuringValidation && !restored.authenticated());
        if (mode == "auto")
            CHECK(!restored.needsTransferService());
        CHECK(restored.m_reports.value(id).toObject()["_defer_photo_sync"].toBool() == (mode != "resume"));
        if (mode == "edit") {
            restored.m_current = restored.m_reports.value(id).toObject();
            restored.m_template = restored.m_current["template"].toObject();
            restored.answer("FIN.03", "", note + " / Mais tarde");
            CHECK(restored.flushEdits());
        }
        if (mode == "logout") {
            CHECK(restored.logout());
            restored.m_user = user;
            restored.loadUser();
        } else if (mode == "expired") {
            CHECK(await([&] { return !restored.sessionPending() && !restored.m_refreshing; }));
            CHECK(!restored.authenticated());
        } else {
            CHECK(await([&] { return restored.authenticated() && !restored.m_refreshing; }));
            if (mode == "overlap" || mode == "resume") {
                CHECK(restored.m_autoSync.isActive() && !restored.m_syncing);
                CHECK(restored.backgroundTransferActive());
            }
            CHECK(await([&] { return !restored.m_autoSync.isActive() && !restored.m_syncing && !restored.m_refreshing; }));
        }
        const auto saved = restored.m_reports.value(id).toObject();
        const bool sent = mode == "send" || mode == "validating" || mode == "overlap" || mode == "resume";
        CHECK(!restored.backgroundTransferActive());
        CHECK(!restored.needsTransferService());
        qInfo() << mode << "catalogue checks" << checks << "drafts" << saves << "photos" << uploads;
        CHECK(!restored.m_manualSyncRequested && !unauthorized);
        CHECK(saves == int(sent) && uploads == int(sent));
        CHECK(saved["dirty"].toBool() == !sent && saved["_defer_photo_sync"].toBool() == !sent);
        CHECK(saved["photos"].toArray().first().toObject()["uploaded"].toBool() == sent);
        CHECK(read(QUrl(photo["path"].toString()).toLocalFile()) == bytes);
        if (mode == "edit")
            CHECK(saved["payload"].toObject()["answers"].toObject()["FIN.03"].toObject()["notes"] == note + " / Mais tarde");
        return true;
    }

    static bool sessionExpiry(const QString &root) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        for (const auto &stage : {QString("draft-401"), QString("photo-401"), QString("photo"),
                                  QString("read"), QString("draft")}) {
            QTcpServer server;
            CHECK(server.listen(QHostAddress::LocalHost));
            Lem client(root + "/" + stage);
            client.demo();
            client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
            client.m_token = "test-first";
            const auto account = client.m_user;
            const auto note = QStringLiteral("Ligação Âncora / first shift");
            client.answer("FIN.03", "", note);
            const auto source = root + "/image.png";
            QImage image(36, 20, QImage::Format_RGB32);
            image.fill(Qt::cyan);
            CHECK(image.save(source));
            for (const auto &key : {"FIN.03", "EST.01"}) {
                client.attach(key, QUrl::fromLocalFile(source));
                CHECK(await([&] { return !client.attachingFiles(); }));
            }
            const auto id = client.m_current["id"].toString();
            CHECK(client.releasePhotoSync(id));
            const auto draft = client.m_current;
            const auto photos = draft["photos"].toArray();
            CHECK(photos.size() == 2);
            const auto original = read(source);
            const auto digest = QString::fromLatin1(QCryptographicHash::hash(original, QCryptographicHash::Sha256).toHex());
            auto remote = draft;
            remote["revision"] = 1;
            remote["photos"] = QJsonArray{};
            bool created = false;
            QTcpSocket *pending = nullptr;
            QJsonObject held;
            int missingSession = 0;
            int accepted = 0;
            bool validUpload = true;
            readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
                if (request.startsWith("GET /api/work-orders")) {
                    reply(socket, "401 Unauthorized", {});
                    return;
                }
                if (!request.toLower().contains("authorization: bearer test-")) {
                    ++missingSession;
                    reply(socket, "401 Unauthorized", {});
                    return;
                }
                if (request.startsWith("GET ")) {
                    if (stage == "read" && !pending) {
                        pending = socket;
                        held = {{"exists", false}};
                    } else
                        reply(socket, "200 OK", created ? remote : QJsonObject{{"exists", false}});
                    return;
                }
                const bool upload = request.contains("/photos/");
                if (request.contains("test-first") && (stage == "draft-401" || (upload && stage == "photo-401"))) {
                    reply(socket, "401 Unauthorized", {});
                    return;
                }
                if (!upload) {
                    created = true;
                    if (stage == "draft" && !pending) {
                        pending = socket;
                        held = remote;
                    } else
                        reply(socket, "200 OK", remote);
                    return;
                }
                if (accepted >= photos.size() || !request.contains(original) ||
                    !request.contains(photos[accepted].toObject()["id"].toString().toUtf8())) {
                    validUpload = false;
                    reply(socket, "400 Bad Request", {});
                    return;
                }
                auto photo = photos.at(accepted).toObject();
                ++accepted;
                photo.remove("path");
                photo["digest"] = digest;
                auto uploaded = remote["photos"].toArray();
                uploaded.append(photo);
                remote["photos"] = uploaded;
                if (stage == "photo" && !pending) {
                    pending = socket;
                    held = photo;
                } else
                    reply(socket, "200 OK", photo);
            });
            client.m_syncIds = {id};
            client.m_syncing = true;
            client.syncNext(0);
            if (!stage.endsWith("-401")) {
                // A background request expires while a previously authorized
                // read or upload is still returning a valid acknowledgement.
                CHECK(await([&] { return pending != nullptr; }));
                client.refreshOrders();
                CHECK(await([&] { return !client.authenticated(); }));
                reply(pending, "200 OK", held);
            }
            CHECK(await([&] { return !client.m_syncing; }));
            qInfo() << stage << "requests after expiry" << missingSession << "accepted photos" << accepted;
            CHECK(!client.authenticated() && client.m_current["dirty"].toBool());
            CHECK(missingSession == 0);
            CHECK(accepted == (stage == "photo" ? 1 : 0));
            // Load another account and then the original without storing credentials.
            client.m_user = {{"id", "other-tech"}, {"role", "tech"}};
            client.m_token = "test-second";
            client.loadUser();
            CHECK(client.m_reports.isEmpty() && client.m_current.isEmpty());
            client.m_user = account;
            client.m_token = "test-renewed";
            client.loadUser();
            const auto saved = client.m_reports.value(id).toObject();
            CHECK(saved["dirty"].toBool() && saved["payload"] == draft["payload"]);
            for (const auto &photo : saved["photos"].toArray())
                CHECK(read(QUrl(photo.toObject()["path"].toString()).toLocalFile()) == original);
            client.m_syncIds = {id};
            client.m_syncing = true;
            client.syncNext(0);
            CHECK(await([&] { return !client.m_syncing; }));
            CHECK(!client.m_reports.value(id).toObject()["dirty"].toBool());
            CHECK(accepted == 2 && validUpload && missingSession == 0);
        }
        return true;
    }

    static bool multipartUploads(const QString &root) {
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        QByteArray received;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
            received = request;
            reply(socket, "200 OK", {});
        });
        Lem client(root);
        client.net.setProxy(QNetworkProxy::NoProxy);
        client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
        const auto payload = QByteArray::fromHex("004c454d0d0aff012d2d");
        const auto note = QStringLiteral("Âncora · Estação / Field");
        const QString photoPath = root + "/photo.jpg";
        CHECK(write(photoPath, payload));
        QByteArray previousBoundary;
        for (const bool photo : {false, true}) {
            QFile *file = photo ? new QFile(photoPath) : nullptr;
            if (file) CHECK(file->open(QIODevice::ReadOnly));
            const QString method = photo ? "PUT" : "POST";
            bool accepted = false;
            received.clear();
            client.multipart(method, "/fixture", {{"note", note}}, photo ? photoPath : "stations.xlsx",
                             photo ? QByteArray{} : payload, [&](QByteArray) { accepted = true; }, {}, file);
            CHECK(await([&] { return accepted; }));
            CHECK(received.startsWith(method.toLatin1() + " /fixture "));
            const auto bodyOffset = received.indexOf("\r\n\r\n");
            CHECK(bodyOffset > 0);
            const QByteArray prefix = "content-type: multipart/form-data; boundary=";
            QByteArray boundary;
            for (const auto &header : received.left(bodyOffset).split('\n'))
                if (header.toLower().startsWith(prefix)) boundary = header.mid(prefix.size()).trimmed();
            CHECK(!boundary.isEmpty() && boundary != previousBoundary);
            for (const char c : boundary)
                CHECK(QByteArray("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.").contains(c));
            const auto body = received.mid(bodyOffset + 4);
            CHECK(body.startsWith("--" + boundary + "\r\n"));
            CHECK(body.contains("\r\n\r\n" + note.toUtf8() + "\r\n--" + boundary + "\r\n"));
            CHECK(body.endsWith("\r\n\r\n" + payload + "\r\n--" + boundary + "--\r\n"));
            previousBoundary = boundary;
        }
        return true;
    }

    static QByteArray read(const QString &path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return {};
        return file.readAll();
    }
    static bool write(const QString &path, const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
    }
    static bool wait(Lem &client) {
        QElapsedTimer timer;
        timer.start();
        while (client.busy() && timer.elapsed() < 5000)
            QCoreApplication::processEvents();
        return !client.busy();
    }

    static bool checkpoint(const QString &root, bool correction, bool failCommit) {
        Lem client(root);
        client.demo();
        const QString charger = "demo-charger";
        const auto originalId = client.m_current["id"].toString();
        const auto originalStart = QStringLiteral("2026-11-16T09:30:00Z");
        const auto originalEnd = QStringLiteral("2026-11-16T11:00:00Z");
        const auto newStart = QStringLiteral("2026-11-17T09:30:00Z");
        const auto newEnd = QStringLiteral("2026-11-17T11:00:00Z");

        QImage photo(40, 30, QImage::Format_RGB32);
        photo.fill(Qt::cyan);
        const auto source = root + "/evidence.png";
        CHECK(photo.save(source));
        client.attach("SITE.02", QUrl::fromLocalFile(source));
        const auto photos = client.m_current["photos"].toArray();
        CHECK(photos.size() == 1);
        const auto evidence = QUrl(photos.first().toObject()["path"].toString()).toLocalFile();
        const auto evidenceBytes = read(evidence);
        CHECK(!evidenceBytes.isEmpty());

        // The correction fixture owns an editing copy and retains a separate closed original.
        auto original = client.m_current;
        if (correction) {
            auto payload = client.m_current["payload"].toObject();
            payload["started"] = originalStart;
            payload["finished"] = originalEnd;
            client.m_current["payload"] = payload;
            client.m_current["started"] = originalStart;
            client.m_current["finished"] = originalEnd;
            original = client.m_current;
            original["status"] = "closed";
            original["revision"] = 3;
            original["dirty"] = false;
            client.m_reports[originalId] = original;
            client.m_current["id"] = "correction-copy";
            client.m_current["correction"] = QJsonObject{{"state", "editing"},
                                                         {"editor_id", client.m_user["id"]},
                                                         {"source_id", originalId}};
        }
        const auto editedId = client.m_current["id"].toString();
        client.m_reports[editedId] = client.m_current;
        CHECK(client.persist());

        const auto cache = client.cacheDir() + "/cache.json";
        const auto cacheBytes = read(cache);
        CHECK(!cacheBytes.isEmpty());
        const auto journal = client.editPath(editedId);
        CHECK(!QFileInfo::exists(journal));
        client.answer("SITE.02", "NOK", "Keep this pending journal");
        CHECK(client.saving());
        const auto before = client.m_current;
        const auto reports = client.m_reports;
        const auto sections = client.m_template;
        const auto change = [&] {
            return correction ? client.setCorrectionTimes(newStart, newEnd) : client.openReport(charger);
        };

        QFile lockedCache(cache);
        if (failCommit) {
            // A Windows QFile shares reads/writes but denies deletion. QSaveFile can
            // write its temporary file, then fails at the atomic replacement.
            CHECK(lockedCache.open(QIODevice::ReadOnly));
            QSaveFile probe(cache);
            CHECK(probe.open(QIODevice::WriteOnly));
            CHECK(probe.write(cacheBytes) == cacheBytes.size());
            CHECK(!probe.commit());
        } else {
            CHECK(QFile::rename(cache, cache + ".backup"));
            CHECK(QDir().mkdir(cache));
            QSaveFile probe(cache);
            CHECK(!probe.open(QIODevice::WriteOnly));
        }

        CHECK(!change());
        CHECK(client.message().contains(correction ? "datas anteriores" : "rascunho não foi criado"));
        CHECK(client.m_current == before);
        CHECK(client.m_reports == reports);
        CHECK(client.m_template == sections);
        CHECK(!client.saving());
        CHECK(read(evidence) == evidenceBytes);
        CHECK(QJsonDocument::fromJson(read(journal)).object() == before);
        if (failCommit) {
            lockedCache.close();
        } else {
            CHECK(QDir().rmdir(cache));
            CHECK(QFile::rename(cache + ".backup", cache));
        }
        CHECK(read(cache) == cacheBytes);

        // Open the durable state with a fresh controller before retrying, so a
        // later successful checkpoint cannot mask a lost journal or stale date.
        Lem reloaded(root);
        reloaded.m_server = client.m_server;
        reloaded.m_user = client.m_user;
        reloaded.loadUser();
        CHECK(reloaded.m_reports == reports);
        CHECK(!reloaded.localSaveError());

        CHECK(change());
        CHECK(client.message().contains(correction ? "Datas da correção guardadas" : "Novo rascunho guardado"));
        CHECK(read(evidence) == evidenceBytes);
        reloaded.loadUser();
        const auto savedId = client.m_current["id"].toString();
        CHECK(reloaded.m_reports.contains(savedId));
        const auto saved = reloaded.m_reports.value(savedId).toObject();
        if (correction) {
            CHECK(!QFileInfo::exists(journal));
            CHECK(savedId == editedId);
            CHECK(saved["started"] == newStart);
            CHECK(saved["finished"] == newEnd);
            const auto payload = saved["payload"].toObject();
            CHECK(payload["started"] == newStart);
            CHECK(payload["finished"] == newEnd);
            CHECK(payload["answers"] == before["payload"].toObject()["answers"]);
            CHECK(saved["photos"] == photos);
            CHECK(saved["dirty"].toBool());
            CHECK(saved["_edit_seq"].toDouble() == before["_edit_seq"].toDouble() + 1);
            CHECK(reloaded.m_reports.value(originalId).toObject() == original);
        } else {
            CHECK(savedId != editedId);
            CHECK(saved["status"] == "draft");
            CHECK(saved["dirty"].toBool());
            CHECK(saved["charger_id"] == charger);
            CHECK(saved["payload"].toObject()["started"] == saved["started"]);
            auto previous = before;
            // A successful switch releases deferred photos in the old report.
            // This creates a newer journal after checkpointing the draft.
            CHECK(previous.take("_defer_photo_sync").toBool());
            previous["_edit_seq"] = before["_edit_seq"].toDouble() + 1;
            CHECK(reloaded.m_reports.value(editedId).toObject() == previous);
        }
        qInfo() << "PASS: checkpoint" << (correction ? "correction dates" : "new draft")
                << (failCommit ? "commit failure" : "open failure") << "rollback, retry and reload";
        return true;
    }

    static bool recoveryBackup(const QString &root, const QString &scenario) {
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        Lem client(root);
        client.demo();
        client.net.setProxy(QNetworkProxy::NoProxy);
        client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
        client.m_token = "local-test-session";
        client.m_autoSync.stop();
        client.answer("FIN.03", "", QStringLiteral("Inspeção Ângela / Unsynced"));
        QImage photo(40, 30, QImage::Format_RGB32);
        photo.fill(Qt::cyan);
        const auto source = root + "/source.png";
        CHECK(photo.save(source));
        client.attach("EST.01", QUrl::fromLocalFile(source));
        CHECK(client.flushEdits());
        const auto id = client.m_current["id"].toString();
        auto original = client.m_current;
        auto images = original["photos"].toArray();
        auto image = images.first().toObject();
        const auto path = QUrl(image["path"].toString()).toLocalFile();
        const auto bytes = read(path);
        CHECK(!bytes.isEmpty());
        auto damaged = bytes;
        damaged[damaged.size() / 2] ^= 1;
        if (scenario == "corrupt")
            image.remove("size"); // Older reports may lack size and digest.
        if (scenario == "cached") {
            image["uploaded"] = true;
            image["digest"] = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        }
        images[0] = image;
        original["photos"] = images;
        original["revision"] = 1;
        original["_conflict"] = true;
        client.m_current = original;
        CHECK(client.checkpointReport(original, "Fixture failed"));
        if (scenario == "source") {
            CHECK(QFile::remove(path));
            client.downloadReportPhotos();
            CHECK(!client.downloadingPhotos() && client.m_downloads.isEmpty());
            CHECK(client.photoDownloadSummary()["unavailable"].toInt() == 1);
            CHECK(!QFileInfo::exists(path));
        }
        if (scenario == "source" || scenario == "cached") {
            CHECK(write(path, scenario == "source" ? bytes.chopped(1) : damaged));
            client.copyLocalReport();
            CHECK(wait(client));
            CHECK(client.m_current["id"] == id);
            CHECK(!client.m_reports.value(id).toObject().contains("_conflict_copy_id"));
            if (scenario == "source")
                CHECK(client.photoDownloadSummary()["unavailable"].toInt() == 1);
            CHECK(write(path, bytes));
        }
        client.copyLocalReport();
        CHECK(wait(client));
        const auto copy = client.m_current;
        CHECK(copy["id"] != id);
        const auto duplicate = QUrl(copy["photos"].toArray().first().toObject()["path"].toString()).toLocalFile();
        CHECK(read(duplicate) == bytes);

        // A partially restored backup must not authorize replacing an offline draft.
        CHECK(write(duplicate, scenario == "corrupt" ? damaged : bytes.chopped(1)));
        client.m_current = client.m_reports.value(id).toObject();
        auto remote = original;
        remote["revision"] = 2;
        remote.remove("_conflict");
        remote["photos"] = QJsonArray{};
        int reads = 0;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &) {
            ++reads;
            reply(socket, "200 OK", remote);
        });
        client.useServerReport();
        CHECK(wait(client));
        CHECK(reads == 0 && client.m_current["_conflict"].toBool());
        Lem restored(root);
        restored.m_server = client.m_server;
        restored.m_user = client.m_user;
        restored.loadUser();
        const auto pending = restored.m_reports.value(id).toObject();
        CHECK(pending["dirty"].toBool() && pending["payload"] == original["payload"]);
        CHECK(read(path) == bytes && pending["photos"] == original["photos"]);
        CHECK(write(duplicate, bytes));
        client.useServerReport();
        client.m_token.clear();
        CHECK(wait(client) && reads == 0 && client.m_current["_conflict"].toBool());
        client.m_token = "renewed-test-session";
        client.useServerReport();
        CHECK(wait(client) && reads == 1 && client.m_current["revision"] == 2);
        CHECK(read(duplicate) == bytes);
        return true;
    }

    static bool cameraReplay(const QString &root) {
        const auto cache = root + "/returned";
        const auto folder = cache + "/camera";
        CHECK(QDir().mkpath(folder));
        const auto mailbox = cache + "/camera-result.json";
        const auto source = folder + "/capture-171.png";
        QImage photo(48, 32, QImage::Format_RGB32);
        photo.fill(Qt::cyan);
        CHECK(photo.save(source));
        const auto bytes = read(source);
        Lem client(root);
        client.demo();
        client.answer("FIN.03", "", QStringLiteral("Ligação Âncora / field"));
        CHECK(client.flushEdits());
        const auto id = client.m_current["id"].toString();
        QJsonObject result{{"reportId", id}, {"checkpoint", "EST.01"}, {"path", source}};
        // A failed Java mailbox write must also terminate a cancelled capture.
        client.m_cameraPending = true;
        client.m_cameraResultFallback = R"({"error":"Captura cancelada."})";
        client.consumeCameraResult(cache);
        CHECK(!client.m_cameraPending && client.m_cameraResultFallback.isEmpty());
        CHECK(client.message() == "Captura cancelada.");
        CHECK(write(mailbox, QJsonDocument(result).toJson()));
        // A second technician may have a read-only copy of this draft.
        Lem observer(root);
        observer.m_server = client.m_server;
        observer.m_user = {{"id", "other-tech"}, {"role", "tech"}};
        observer.m_reports = client.m_reports;
        observer.consumeCameraResult(cache);
        CHECK(QFile::exists(source) && QFile::exists(mailbox));
        CHECK(observer.m_reports.value(id).toObject()["photos"].toArray().isEmpty());
        client.consumeCameraResult(cache);
        CHECK(!QFile::exists(source) && !QFile::exists(mailbox));
        const auto first = client.m_current;
        CHECK(first["photos"].toArray().size() == 1);

        // Simulate process death after the journal commit but before the two unlinks.
        CHECK(write(source, bytes) && write(mailbox, QJsonDocument(result).toJson()));
        Lem restored(root);
        restored.m_server = client.m_server;
        restored.m_user = client.m_user;
        restored.loadUser();
        CHECK(restored.m_reports.value(id).toObject()["photos"] == first["photos"]);
        restored.consumeCameraResult(cache);
        const auto replay = restored.m_reports.value(id).toObject();
        qInfo() << "Camera replay" << replay["photos"].toArray().size() << "attachments";
        CHECK(replay["photos"] == first["photos"] && replay["_edit_seq"] == first["_edit_seq"]);
        CHECK(replay["payload"] == first["payload"] && replay["dirty"].toBool());
        CHECK(!QFile::exists(source) && !QFile::exists(mailbox));

        CHECK(write(source, bytes));
        restored.m_cameraPending = true;
        restored.m_cameraResultFallback = QJsonDocument(result).toJson();
        restored.consumeCameraResult(cache);
        CHECK(!restored.m_cameraPending && restored.m_cameraResultFallback.isEmpty());
        CHECK(!QFile::exists(source));
        CHECK(restored.m_reports.value(id).toObject()["photos"] == first["photos"]);

        // A crash can leave the journal and camera result but lose the new
        // private copy. Repair the same attachment before the first upload.
        const auto stored = QUrl(replay["photos"].toArray().first().toObject()["path"].toString()).toLocalFile();
        for (const bool missing : {true, false}) {
            CHECK(missing ? QFile::remove(stored) : write(stored, bytes.left(16)));
            restored.loadUser();
            CHECK(write(source, bytes) && write(mailbox, QJsonDocument(result).toJson()));
            restored.consumeCameraResult(cache);
            CHECK(read(stored) == bytes);
            CHECK(restored.m_reports.value(id).toObject() == replay);
            CHECK(!QFile::exists(source) && !QFile::exists(mailbox));
        }

        // Never overwrite unrelated content, even if its length is plausible.
        const auto different = QByteArray(16, 'x');
        CHECK(write(stored, different) && write(source, bytes) && write(mailbox, QJsonDocument(result).toJson()));
        restored.consumeCameraResult(cache);
        CHECK(read(stored) == different && read(source) == bytes);
        CHECK(restored.m_reports.value(id).toObject() == replay);
        CHECK(write(stored, bytes));

        auto uploaded = replay;
        auto acknowledged = replay["photos"].toArray().first().toObject();
        acknowledged["uploaded"] = true;
        acknowledged["digest"] = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        acknowledged.remove("path");
        uploaded["photos"] = QJsonArray{acknowledged};
        restored.m_reports[id] = uploaded;
        restored.m_current = {{"id", "other-draft"}};
        CHECK(write(source, bytes) && write(mailbox, QJsonDocument(result).toJson()));
        restored.consumeCameraResult(cache);
        CHECK(restored.m_current["id"] == "other-draft");
        CHECK(restored.m_reports.value(id).toObject() == uploaded);
        CHECK(!QFile::exists(source) && !QFile::exists(mailbox));
        restored.m_reports[id] = replay;

        // The same photo selected in a second independent capture is a new attachment.
        const auto second = folder + "/capture-172.png";
        result["path"] = second;
        CHECK(write(second, bytes) && write(mailbox, QJsonDocument(result).toJson()));
        restored.consumeCameraResult(cache);
        const auto images = restored.m_reports.value(id).toObject()["photos"].toArray();
        CHECK(images.size() == 2 && images[0].toObject()["id"] != images[1].toObject()["id"]);
        for (const auto &image : images)
            CHECK(read(QUrl(image.toObject()["path"].toString()).toLocalFile()) == bytes);
        return true;
    }

    static bool recoverRemoteCopy(const QString &root) {
        Lem client(root);
        client.demo();
        const auto id = client.m_current.value("id").toString();
        const auto cache = client.cacheDir() + "/cache.json";
        const QString sourceId = "remote-source";
        const QJsonObject placeholder{{"charger_id", QJsonValue::Null},
                                      {"contract_id", QJsonValue::Null},
                                      {"snapshot", QJsonValue::Null}};

        // A 0.20.1 copy followed by a catalogue refresh left this exact object.
        // Recover the real draft, including edits newer than the checkpoint.
        client.m_reports[sourceId] = placeholder;
        CHECK(client.persist());
        client.answer("MAN.11", "30", "");
        client.answer("MAN.13", "23", "");
        CHECK(client.flushEdits());
        const auto draft = client.m_current;
        client.loadUser();
        CHECK(!client.localSaveError() && !client.m_reports.contains(sourceId));
        CHECK(client.m_reports.value(id).toObject().value("payload") == draft.value("payload"));
        CHECK(client.persist());
        client.loadUser();
        CHECK(!client.localSaveError() && !client.m_reports.contains(sourceId));
        CHECK(client.m_reports.value(id).toObject().value("payload") == draft.value("payload"));

        // A similar record with any content must still stop writes and cleanup.
        const auto good = QJsonDocument::fromJson(read(cache)).object();
        for (const auto &key : {"charger_id", "snapshot", "notes", "photos"}) {
            auto damaged = placeholder;
            damaged[key] = "Intervenção à noite / night shift";
            auto reports = good.value("reports").toObject();
            reports[sourceId] = damaged;
            auto checkpoint = good;
            checkpoint["reports"] = reports;
            const auto bytes = QJsonDocument(checkpoint).toJson();
            CHECK(write(cache, bytes));
            client.loadUser();
            CHECK(client.localSaveError() && !client.persist());
            CHECK(read(cache) == bytes);
        }
        return true;
    }

    static bool storage(const QString &root) {
        CHECK(recoverRemoteCopy(root + "/remote-copy"));
        CHECK(cameraReplay(root + "/camera-restart"));
        for (const auto &kind : {"source", "cached", "backup", "corrupt"})
            CHECK(recoveryBackup(root + "/" + kind, kind));
        CHECK(checkpoint(root + "/draft-open", false, false));
        CHECK(checkpoint(root + "/correction-open", true, false));
#ifdef Q_OS_WIN
        CHECK(checkpoint(root + "/draft-commit", false, true));
        CHECK(checkpoint(root + "/correction-commit", true, true));
#endif
        for (const auto &kind :
             {"syntax", "shape", "record-shape", "journal", "journal-shape", "unreadable"}) {
            Lem client(root + '/' + kind);
            client.demo();
            client.answer("MAN.01", "Unsynced field observation", "Keep this work");
            QImage photo(40, 30, QImage::Format_RGB32);
            photo.fill(Qt::cyan);
            const auto source = root + "/source.png";
            CHECK(photo.save(source));
            client.attach("EST.01", QUrl::fromLocalFile(source));
            CHECK(client.persist());
            const auto report = client.m_current;
            const auto evidence = report["photos"].toArray()[0].toObject()["path"].toString();
            const auto cache = client.cacheDir() + "/cache.json";
            const auto goodCache = read(cache);
            const auto journal = client.editPath(report["id"].toString());
            const auto damaged = QByteArray("{ interrupted write");
            QByteArray damagedJournal = damaged;
            if (QString(kind) == "journal-shape") {
                auto partial = report;
                partial["payload"] = QJsonArray{};
                damagedJournal = QJsonDocument(partial).toJson();
                CHECK(write(journal, damagedJournal));
            } else if (QString(kind) == "journal")
                CHECK(write(journal, damaged));
            else if (QString(kind) == "record-shape") {
                auto checkpoint = QJsonDocument::fromJson(goodCache).object();
                auto reports = checkpoint["reports"].toObject();
                auto partial = report;
                partial["payload"] = QJsonArray{};
                reports[report["id"].toString()] = partial;
                checkpoint["reports"] = reports;
                CHECK(write(cache, QJsonDocument(checkpoint).toJson()));
            } else if (QString(kind) == "shape")
                CHECK(write(cache, "{\"reports\":\"invalid\"}"));
            else if (QString(kind) == "unreadable") {
                CHECK(QFile::rename(cache, cache + ".recovery"));
                CHECK(QDir().mkdir(cache));
            } else
                CHECK(write(cache, damaged));
            const auto original = QString(kind) == "unreadable" ? goodCache : read(cache);
            client.loadUser();
            CHECK(client.localSaveError());
            CHECK(!client.persist());
            CHECK(!client.saveEdits(report));
            client.queueEdits(report);
            CHECK(!client.flushEdits());
            const auto identity = client.m_user;
            CHECK(!identity.isEmpty() && !client.logout());
            CHECK(client.m_user == identity && client.localSaveError());
            client.m_token = "test-session-do-not-send";
            client.startSync(true);
            CHECK(!client.m_syncing && client.m_transfers.isEmpty());
            client.m_token.clear();
            client.clearLocalCopies();
            client.cleanPhotoCache();
            CHECK(QFileInfo::exists(QUrl(evidence).toLocalFile()));
            if (QString(kind).startsWith("journal"))
                CHECK(read(journal) == damagedJournal);
            if (QString(kind) == "unreadable") {
                CHECK(QFileInfo(cache).isDir());
                CHECK(read(cache + ".recovery") == goodCache);
            } else
                CHECK(read(cache) == original);
            // A repaired checkpoint/journal can be reloaded; recovery is not a permanent lock.
            if (QString(kind) == "unreadable")
                CHECK(QDir().rmdir(cache));
            CHECK(write(cache, goodCache));
            if (QString(kind).startsWith("journal"))
                CHECK(QFile::remove(journal));
            client.loadUser();
            CHECK(!client.localSaveError());
            CHECK(client.m_reports[report["id"].toString()].toObject()["payload"] ==
                  report["payload"]);
            CHECK(client.persist());
            client.m_busy = true;
            CHECK(!client.logout() && client.m_user == identity);
            client.m_busy = false;
            CHECK(client.logout() && client.m_user.isEmpty());
        }
        return true;
    }
    static bool signature(const QString &root) {
        Lem client(root);
        client.demo();
        client.answer("FIN.02", "Original technician", "");
        QImage image(80, 30, QImage::Format_RGB32);
        image.fill(Qt::black);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        CHECK(image.save(&buffer, "PNG"));
        const auto sentBeforeSigning = client.m_current;
        client.m_syncing = true;
        client.m_refreshing = true;
        CHECK(client.saveSignature("FIN.02",
                                   "data:image/png;base64," + QString::fromLatin1(png.toBase64())));
        CHECK(client.mergeSync(sentBeforeSigning, true));
        CHECK(client.m_current["dirty"].toBool());
        CHECK(client.m_current["payload"].toObject()["signatures"].toObject().contains("FIN.02"));
        client.m_syncing = false;
        client.m_refreshing = false;
        // A migrated correction can contain historical signatures whose keys
        // no longer match a current checkpoint. Copies still own new photo IDs.
        auto historicalPayload = client.m_current["payload"].toObject();
        historicalPayload["legacy_signatures"] = QJsonObject{{"PC99.01",
            historicalPayload["signatures"].toObject()["FIN.02"]}};
        client.m_current["payload"] = historicalPayload;
        client.m_reports[client.m_current["id"].toString()] = client.m_current;
        const auto originalId = client.m_current["id"].toString();
        const auto original = client.m_current;
        const auto signatureId = original["payload"]
                                     .toObject()["signatures"]
                                     .toObject()["FIN.02"]
                                     .toObject()["photo_id"];
        // Real pre-v6 signatures move entirely into the historical collection.
        auto archivedOnly = historicalPayload;
        archivedOnly.remove("signatures");
        client.m_current["payload"] = archivedOnly;
        CHECK(!client.editPhoto(signatureId.toString(), 1, 0, 0, 1, 1));
        CHECK(client.m_current["photos"] == original["photos"]);
        client.m_current = original;
        client.copyLocalReport();
        CHECK(wait(client));
        CHECK(client.m_current["id"] != originalId);
        const auto copied = client.m_current;
        const auto signature =
            copied["payload"].toObject()["signatures"].toObject()["FIN.02"].toObject();
        const auto photo = copied["photos"].toArray()[0].toObject();
        CHECK(signature["photo_id"] == photo["id"]);
        CHECK(signature["photo_id"] != signatureId);
        CHECK(copied["payload"].toObject()["legacy_signatures"].toObject()["PC99.01"].toObject()["photo_id"] == photo["id"]);
        CHECK(signature["signed_by"] == "Original technician");
        CHECK(client.m_reports[originalId].toObject()["payload"] == original["payload"]);
        CHECK(read(QUrl(photo["path"].toString()).toLocalFile()) == png);
        Lem reloaded(root);
        reloaded.demo();
        reloaded.openReport("demo-charger", copied["id"].toString());
        CHECK(reloaded.m_current["payload"] == copied["payload"]);
        // Removing the image from the copy must also retire its historical
        // signature reference. The original keeps both references and its file.
        reloaded.removePhoto(photo["id"].toString());
        const auto removedPayload = reloaded.m_current["payload"].toObject();
        CHECK(!removedPayload["signatures"].toObject().contains("FIN.02"));
        CHECK(!removedPayload["legacy_signatures"].toObject().contains("PC99.01"));
        CHECK(reloaded.m_reports[originalId].toObject()["payload"] == original["payload"]);
        CHECK(read(QUrl(original["photos"].toArray()[0].toObject()["path"].toString()).toLocalFile()) == png);
        // Invalid source references must not produce a misleading 'complete' backup.
        client.m_current = original;
        auto payload = original["payload"].toObject();
        auto signatures = payload["signatures"].toObject();
        auto broken = signatures["FIN.02"].toObject();
        broken["photo_id"] = "missing-photo";
        signatures["FIN.02"] = broken;
        payload["signatures"] = signatures;
        client.m_current["payload"] = payload;
        client.m_reports[originalId] = client.m_current;
        const auto count = client.m_reports.size();
        client.copyLocalReport();
        CHECK(wait(client));
        CHECK(client.m_reports.size() == count);
        CHECK(client.m_current["id"] == originalId);
        return true;
    }
    static bool rotation(const QString &root) {
        Lem client(root); client.demo();
        QImage source(24, 12, QImage::Format_RGB32);
        source.fill(Qt::white);
        for (int y = 0; y < 6; ++y)
            for (int x = 0; x < 12; ++x) source.setPixelColor(x, y, Qt::red);
        const auto path = root + "/rotation-source.png";
        CHECK(source.save(path));
        client.attach("MAN.14", QUrl::fromLocalFile(path));
        auto report = client.m_current;
        auto photos = report["photos"].toArray();
        auto uploaded = photos[0].toObject();
        uploaded["uploaded"] = true;
        uploaded["digest"] = QString(64, '0');
        photos[0] = uploaded;
        report["photos"] = photos;
        client.m_current = report;
        client.m_reports[report["id"].toString()] = report;
        client.rotatePhoto(uploaded["id"].toString());
        CHECK(wait(client));
        CHECK(client.m_current == report);
        uploaded["digest"] = QString::fromLatin1(QCryptographicHash::hash(read(path), QCryptographicHash::Sha256).toHex());
        photos[0] = uploaded; report["photos"] = photos;
        client.m_current = report; client.m_reports[report["id"].toString()] = report;
        for (int turn = 0; turn < 4; ++turn) {
            const auto previous = client.m_current["photos"].toArray()[0].toObject();
            client.rotatePhoto(previous["id"].toString()); CHECK(wait(client));
            const auto rotated = client.m_current["photos"].toArray()[0].toObject();
            CHECK(rotated["id"] != previous["id"] && !rotated["uploaded"].toBool());
            CHECK(!rotated.contains("digest"));
            CHECK(client.m_current["deleted_photos"].toArray().contains(previous["id"]));
            const QImage pixels(QUrl(rotated["path"].toString()).toLocalFile());
            CHECK(pixels.size() == (turn % 2 == 0 ? QSize(12, 24) : QSize(24, 12)));
            if (turn == 0) CHECK(pixels.pixelColor(10, 2) == QColor(Qt::red));
            if (turn == 3) CHECK(pixels == source);
        }
        CHECK(QImage(path) == source); // The user's imported file is never changed.
        // Saving the untouched preview, or completing four preview turns, is a
        // true no-op: retain the ID, upload state, journal and original bytes.
        const auto unchanged = client.m_current;
        const auto unchangedPhoto = unchanged["photos"].toArray()[0].toObject();
        CHECK(client.editPhoto(unchangedPhoto["id"].toString(), 0, 0, 0, 1, 1));
        CHECK(!client.busy() && client.m_current == unchanged);
        CHECK(!client.editPhoto(unchangedPhoto["id"].toString(), -1, 0, 0, 1, 1));
        CHECK(!client.editPhoto(unchangedPhoto["id"].toString(), 4, 0, 0, 1, 1));
        CHECK(client.m_current == unchanged);

        // Exercise every orientation with and without cropping. Distinct pixels
        // reveal a wrong rotation direction or crop coordinates in the old space.
        QImage grid(24, 12, QImage::Format_RGB32);
        for (int y = 0; y < grid.height(); ++y)
            for (int x = 0; x < grid.width(); ++x) grid.setPixelColor(x, y, QColor(x * 10, y * 20, 30));
        const auto gridPath = root + "/grid.png";
        CHECK(grid.save(gridPath));
        for (int turn = 0; turn < 4; ++turn) {
            for (bool crop : {false, true}) {
                const auto cache = root + QString("/edit-%1-%2").arg(turn).arg(crop);
                Lem editor(cache); editor.demo(); editor.attach("MAN.14", QUrl::fromLocalFile(gridPath));
                const auto before = editor.m_current;
                const auto photo = before["photos"].toArray()[0].toObject();
                const auto oldId = photo["id"].toString();
                CHECK(editor.editPhoto(oldId, turn, crop ? .25 : 0, crop ? .25 : 0,
                                       crop ? .5 : 1, crop ? .5 : 1));
                CHECK(wait(editor));
                const auto edited = editor.m_current["photos"].toArray()[0].toObject();
                const QImage pixels(QUrl(edited["path"].toString()).toLocalFile());
                const auto oriented = turn % 2 ? QSize(12, 24) : QSize(24, 12);
                CHECK(pixels.size() == (crop ? oriented / 2 : oriented));
                for (int y = 0; y < pixels.height(); ++y) {
                    for (int x = 0; x < pixels.width(); ++x) {
                        const int px = x + (crop ? oriented.width() / 4 : 0);
                        const int py = y + (crop ? oriented.height() / 4 : 0);
                        const QPoint original = turn == 0 ? QPoint(px, py)
                            : turn == 1 ? QPoint(py, 11 - px)
                            : turn == 2 ? QPoint(23 - px, 11 - py) : QPoint(23 - py, px);
                        CHECK(pixels.pixelColor(x, y) == grid.pixelColor(original));
                    }
                }
                if (turn || crop) {
                    CHECK(edited["id"] != oldId && editor.m_current["photos"].toArray().size() == 1);
                    CHECK(editor.m_current["deleted_photos"].toArray() == QJsonArray{oldId});
                    CHECK(editor.m_current["_edit_seq"].toDouble() == before["_edit_seq"].toDouble() + 1);
                    CHECK(!QFile::exists(QUrl(photo["path"].toString()).toLocalFile()));
                    Lem restored(cache); restored.demo(); restored.openReport("", before["id"].toString());
                    CHECK(restored.m_current["photos"] == editor.m_current["photos"]);
                } else {
                    CHECK(editor.m_current == before);
                }
            }
        }
        CHECK(QImage(gridPath) == grid);
        const auto finalPhotos = client.m_current["photos"];
        client.m_current["status"] = "closed";
        client.rotatePhoto(finalPhotos.toArray()[0].toObject()["id"].toString());
        CHECK(!client.busy() && client.m_current["photos"] == finalPhotos);
        client.m_current["status"] = "draft"; client.m_current["owner_id"] = "another-user";
        client.rotatePhoto(finalPhotos.toArray()[0].toObject()["id"].toString());
        CHECK(!client.busy() && client.m_current["photos"] == finalPhotos);
        return true;
    }
    static bool pendingHistory(const QString &root) {
        Lem client(root);
        client.demo();
        CHECK(fillRequiredAnswers(client, client.m_current));
        CHECK(client.flushEdits());

        // The first v11 PUT succeeded on another device. Its evidence-only
        // CARG.05 row exists, but GET cannot list the file until it arrives.
        auto schema = client.m_template;
        const QString pid = "00000000-0000-0000-0000-000000000005";
        const QJsonObject archived{{"id", "CARG.05"}, {"display_code", "ANT.002"},
                                   {"label", "Medição / Field"}, {"kind", "status"}, {"archived", true}};
        auto groups = schema.value("sections").toArray();
        groups.append(QJsonObject{{"id", "ANT"}, {"title", "Registos anteriores"},
                                  {"items", QJsonArray{archived}}});
        schema["sections"] = groups;
        schema["pending_v10_media"] = QJsonObject{{pid, "CARG.05"}};
        client.m_template = schema;
        client.m_current["template"] = schema;
        client.m_current["revision"] = 1;
        const auto draft = client.m_current;
        const auto id = draft.value("id").toString();
        client.m_reports[id] = draft;
        client.setReviewVisible(true);
        CHECK(await([&] { return !client.reviewingEvidence(); }));
        CHECK(client.reviewEvidenceIssues().contains("CARG.05"));
        client.setReviewVisible(false);
        client.finish();
        CHECK(client.m_current["status"] == "draft" && client.message().contains("ANT.002"));
        CHECK(client.m_current["payload"] == draft["payload"]);

        // Even a closure saved by an earlier release cannot bypass the check
        // via PDF, ZIP or a contract export. Conflict recovery stays usable.
        client.m_current["status"] = "closed";
        CHECK(!client.prepareExport("pdf") && client.message().contains("ANT.002"));
        CHECK(!client.prepareExport("bundle") && client.message().contains("ANT.002"));
        QString error;
        CHECK(ReportPdf::render(client.m_current, &error).isEmpty() && error.contains("ANT.002"));
        client.m_current["_conflict"] = true;
        CHECK(client.prepareExport("recovery"));

        const auto path = root + "/previous.png";
        QImage image(24, 16, QImage::Format_RGB32);
        image.fill(Qt::cyan);
        CHECK(image.save(path));
        const auto size = QFileInfo(path).size();
        const QJsonObject photo{{"id", pid}, {"checkpoint", "CARG.05"}, {"mime", "image/png"},
                                {"path", QUrl::fromLocalFile(path).toString()}, {"size", size},
                                {"uploaded", false}};
        auto photos = draft.value("photos").toArray();
        photos.append(photo);
        auto wrong = photo;
        wrong["checkpoint"] = "EST.01";
        photos.replace(photos.size() - 1, wrong);
        client.m_current = draft;
        client.m_current["photos"] = photos;
        client.finish();
        CHECK(client.m_current["status"] == "draft" && client.message().contains("ANT.002"));

        photos.replace(photos.size() - 1, photo);
        client.m_current["photos"] = photos;
        auto closed = client.m_current;
        closed["status"] = "closed";
        CHECK(ReportPdf::validate(closed).isEmpty()); // Older declarations omit byte counts.
        const auto bytes = read(path);
        CHECK(write(path, bytes.chopped(1)));
        CHECK(ReportPdf::validate(closed).contains("ANT.002"));
        client.finish();
        CHECK(client.m_current["status"] == "draft" && client.message().contains("ANT.002"));
        CHECK(write(path, bytes));
        schema["pending_v10_media_sizes"] = QJsonObject{{pid, size + 1}};
        client.m_template = schema;
        client.m_current["template"] = schema;
        closed["template"] = schema;
        CHECK(ReportPdf::validate(closed).contains("ANT.002"));
        client.finish();
        CHECK(client.m_current["status"] == "draft" && client.message().contains("ANT.002"));

        // The originating device has the full original and can still work offline.
        schema["pending_v10_media_sizes"] = QJsonObject{{pid, size}};
        client.m_template = schema;
        client.m_current["template"] = schema;
        client.m_reports[id] = client.m_current;
        client.setReviewVisible(true);
        CHECK(await([&] { return !client.reviewingEvidence(); }));
        CHECK(client.reviewEvidenceIssues().isEmpty());
        client.setReviewVisible(false);
        client.finish();
        CHECK(client.m_current["status"] == "closed");
        CHECK(client.prepareExport("pdf") && client.prepareExport("bundle"));
        CHECK(ReportPdf::render(client.m_current, &error).startsWith("%PDF-") && error.isEmpty());
        return true;
    }

    static bool reviewVideo(const QString &root) {
        Lem client(root);
        client.demo();
        CHECK(fillRequiredAnswers(client, client.m_current));
        CHECK(client.flushEdits());
        const auto id = client.m_current.value("id").toString();
        // Minimal ISO BMFF headers exercise the local duration check. The
        // server, not this offline fixture, checks the encoded streams.
        const auto clip = QByteArray::fromHex("000000106674797069736f6d00000000"
                                              "000000246d6f6f760000001c6d766864"
                                              "000000000000000000000000000003e8000003e8");
        const auto path = root + "/source.mp4";
        CHECK(write(path, clip));
        CHECK(client.attachToReport(id, "EST.18", QUrl::fromLocalFile(path)));
        auto photos = client.m_current["photos"].toArray();
        auto video = photos.last().toObject();
        CHECK(video["mime"] == "video/mp4");
        const auto cached = QUrl(video["path"].toString()).toLocalFile();
        auto closed = client.m_current;
        closed["status"] = "closed";
        const auto before = client.m_current;

        client.setReviewVisible(true);
        CHECK(await([&] { return !client.reviewingEvidence(); }));
        CHECK(client.reviewEvidenceIssues().isEmpty());
        // Damage after review must still be caught by the final confirmation.
        CHECK(write(cached, clip.chopped(1)));
        client.finish();
        CHECK(client.m_current == before && client.message().contains("vídeo"));
        CHECK(ReportPdf::validate(closed).contains("incompleto"));
        client.setReviewVisible(false);
        client.setReviewVisible(true);
        CHECK(await([&] { return !client.reviewingEvidence(); }));
        CHECK(client.reviewEvidenceIssues().contains("EST.18"));
        client.setReviewVisible(false);

        // A preallocated file of the correct length can still have no header.
        CHECK(write(cached, QByteArray(clip.size(), '\0')));
        QString error;
        CHECK(ReportPdf::render(closed, &error).isEmpty() && error.contains("vídeo"));
        client.finish();
        CHECK(client.m_current == before);
        CHECK(write(cached, clip));
        client.setReviewVisible(true);
        CHECK(await([&] { return !client.reviewingEvidence(); }));
        CHECK(client.reviewEvidenceIssues().isEmpty());
        client.setReviewVisible(false);

        CHECK(QFile::remove(cached));
        client.setReviewVisible(true);
        CHECK(await([&] { return !client.reviewingEvidence(); }));
        CHECK(client.reviewEvidenceIssues().contains("EST.18"));
        client.finish();
        CHECK(client.m_current == before);
        // Upload confirmation removes the local requirement without reopening
        // the dialog. Offline export still needs the file itself.
        video["uploaded"] = true;
        photos.replace(photos.size() - 1, video);
        client.m_current["photos"] = photos;
        client.m_reports[id] = client.m_current;
        emit client.changed();
        CHECK(await([&] { return !client.reviewingEvidence(); }));
        CHECK(client.reviewEvidenceIssues().isEmpty());
        client.setReviewVisible(false);
        client.finish();
        CHECK(client.m_current["status"] == "closed");
        CHECK(!ReportPdf::validate(client.m_current).isEmpty());
        return true;
    }

    static bool reviewText(const QString &root) {
        Lem client(root);
        client.demo();
        CHECK(fillRequiredAnswers(client, client.m_current));
        // A supplementary character counts once for report text. The shorter
        // station identity limit still uses trimmed UTF-16 as at closure.
        const auto prefix = QStringLiteral("Ação Âmbar\nEnglish text \U0001F50C");
        const auto atLimit = [&prefix](int limit) {
            return prefix + QString(limit - prefix.toUcs4().size(), QChar('x'));
        };
        const auto answer = atLimit(LEM_ANSWER_CHARACTERS);
        const auto general = atLimit(LEM_GENERAL_NOTE_CHARACTERS);
        const auto manufacturer = QString(500, QChar('M'));
        client.answer("EST.02", " " + manufacturer + " ", "");
        client.answer("MAN.03", answer, answer);
        client.answer("EST.18", "", general);
        CHECK(client.reviewTextIssues().isEmpty());

        client.answer("EST.02", manufacturer + "A", "");
        client.answer("MAN.03", answer + "A", answer + "B");
        client.answer("EST.18", "", general + "C");
        const auto before = client.m_current.value("payload");
        const auto issues = client.reviewTextIssues();
        CHECK(issues.size() == 3 && issues["EST.02"].toString().contains("500"));
        CHECK(issues["MAN.03"].toString().contains("resposta") && issues["MAN.03"].toString().contains("observação"));
        CHECK(issues["EST.18"].toString().contains(QString::number(LEM_GENERAL_NOTE_CHARACTERS)));
        client.finish();
        CHECK(client.m_current["status"] == "draft" && client.m_current["payload"] == before);
        for (auto it = issues.cbegin(); it != issues.cend(); ++it)
            CHECK(client.message().contains(it.value().toString()));

        // An existing catalogue value is allowed even if changing it would
        // exceed the newer identity limit.
        auto snapshot = client.m_current["snapshot"].toObject();
        auto charger = snapshot["charger"].toObject();
        charger["manufacturer"] = manufacturer + "A";
        snapshot["charger"] = charger;
        client.m_current["snapshot"] = snapshot;
        client.answer("MAN.03", answer, answer);
        client.answer("EST.18", "", general);
        CHECK(client.reviewTextIssues().isEmpty());
        client.finish();
        CHECK(client.m_current["status"] == "closed");
        return true;
    }

    static bool fieldIntegrity(const QString &root) {
        CHECK(reviewText(root + "/text"));
        CHECK(pendingHistory(root + "/history"));
        CHECK(reviewVideo(root + "/video"));
        Lem client(root);
        client.demo();
        CHECK(fillRequiredAnswers(client, client.m_current));
        const auto id = client.m_current["id"].toString();
        auto local = client.m_current;
        for (const auto format : {"PNG", "JPEG"}) {
            const auto path = root + "/" + format;
            QImage image(25, 16, QImage::Format_RGB32);
            image.fill(Qt::green);
            CHECK(image.save(path, format));
            const auto complete = read(path);
            CHECK(write(path, complete.chopped(12)));
            CHECK(!client.attachToReport(id, "EST.01", QUrl::fromLocalFile(path)));
            CHECK(client.m_current["photos"] == local["photos"]);
            if (QByteArrayView(format) == "PNG") {
                auto damaged = complete;
                damaged.back() ^= 1; // Damage the final IEND checksum after all pixels.
                CHECK(write(path, damaged));
                CHECK(!client.attachToReport(id, "EST.01", QUrl::fromLocalFile(path)));
                CHECK(client.m_current["photos"] == local["photos"]);
            }
            CHECK(write(path, complete));
            CHECK(client.attachToReport(id, "EST.01", QUrl::fromLocalFile(path)));
            const auto photo = client.m_current["photos"].toArray().last().toObject();
            const auto cached = QUrl(photo["path"].toString()).toLocalFile();
            // Simulate an interrupted cache write, including a file preallocated
            // to the expected size. Do not schedule a replacement or a deletion.
            const auto before = client.m_current;
            const auto partial = complete.chopped(12);
            for (const auto &damaged : {partial, partial + QByteArray(12, '\0')}) {
                CHECK(write(cached, damaged));
                client.rotatePhoto(photo["id"].toString());
                CHECK(wait(client));
                CHECK(client.m_current == before && read(cached) == damaged);
            }
            CHECK(write(cached, complete.chopped(12)));
            client.finish();
            CHECK(client.m_current["status"] == "draft" && client.message().contains("incompleta"));
            auto forPdf = client.m_current;
            forPdf["status"] = "closed";
            QString error;
            CHECK(ReportPdf::render(forPdf, &error).isEmpty() && error.contains("incompleta"));
            if (QByteArrayView(format) == "PNG") {
                auto damaged = complete;
                damaged.back() ^= 1;
                CHECK(write(cached, damaged));
                client.setReviewVisible(true);
                CHECK(await([&] { return !client.reviewingEvidence(); }));
                CHECK(client.reviewEvidenceIssues().contains("EST.01"));
                client.setReviewVisible(false);
                client.finish();
                CHECK(client.m_current == before && client.message().contains("incompleta"));
                CHECK(ReportPdf::render(forPdf, &error).isEmpty() && error.contains("incompleta"));
            }
            CHECK(write(cached, complete));
            local = client.m_current;
        }
        const auto started = local["started"];
        client.m_current["started"] = QDateTime::currentDateTimeUtc().addDays(2).toString(Qt::ISODate);
        client.finish();
        CHECK(client.m_current["status"] == "draft" && client.message().contains("relógio"));
        client.m_current["started"] = started;
        const auto longNote = QStringLiteral("Âç").repeated(16000);
        for (const auto &section : client.m_template["sections"].toArray())
            for (const auto &entry : section.toObject()["items"].toArray()) {
                const auto item = entry.toObject();
                if (item["kind"] == "notes") client.answer(item["id"].toString(), "", longNote);
            }
        client.finish();
        CHECK(client.m_current["status"] == "draft" && client.message().contains("demasiado grande"));
        for (const auto &section : client.m_template["sections"].toArray())
            for (const auto &entry : section.toObject()["items"].toArray()) {
                const auto item = entry.toObject();
                if (item["kind"] == "notes") client.answer(item["id"].toString(), "", "Ação Âmbar / East");
            }
        client.finish();
        CHECK(client.m_current["status"] == "closed");
        local = client.m_current;
        CHECK(client.persist());
        const auto cacheFile = client.cacheDir() + "/cache.json";
        const auto beforeRefresh = read(cacheFile);
        for (const auto body : {QByteArray("<html>Maintenance</html>"), QByteArray(), QByteArray("{}")})
            CHECK(!client.getPhotos(QJsonDocument::fromJson(body).object(), id));
        auto wrongId = local;
        wrongId["id"] = "wrong-report";
        wrongId["revision"] = 2;
        CHECK(!client.getPhotos(wrongId, id));
        CHECK(!client.m_reports.contains("") && !client.m_reports.contains("wrong-report"));
        CHECK(client.m_current == local && read(cacheFile) == beforeRefresh);
        auto cache = QJsonDocument::fromJson(beforeRefresh).object();
        auto reports = cache["reports"].toObject();
        reports[""] = QJsonObject{{"dirty", false}, {"offline_photos",false}, {"photos",QJsonArray{}}, {"last_access",1}};
        cache["reports"] = reports;
        CHECK(write(cacheFile, QJsonDocument(cache).toJson()));
        Lem restarted(root);
        restarted.demo();
        CHECK(!restarted.localSaveError() && !restarted.m_reports.contains(""));
        CHECK(restarted.openReport("demo-charger"));
        restarted.answer("FIN.03", "", "Outro / other report");
        CHECK(restarted.flushEdits() && restarted.m_reports.contains(id));

        // A late manifest must retain newer local work and filter a pending deletion.
        local["_order_item"] = "original-visit";
        local["_conflict"] = true;
        local["deleted_photos"] = QJsonArray{"removed"};
        client.m_reports[id] = local;
        auto sent = local;
        sent["photos"] = QJsonArray{};
        const QJsonObject remote{{"id", "from-peer"}, {"checkpoint", "EST.01"}, {"mime", "image/png"}};
        auto removed = remote;
        removed["id"] = "removed";
        CHECK(client.mergeSync(sent, true, QJsonArray{remote, removed}));
        const auto merged = client.m_reports[id].toObject();
        CHECK(merged["photos"].toArray().size() == local["photos"].toArray().size() + 1);
        CHECK(merged["photos"].toArray().last().toObject()["id"] == "from-peer");
        CHECK(merged["deleted_photos"] == local["deleted_photos"] && merged["dirty"].toBool());
        QString error;
        QByteArray bytes;
        QBuffer output(&bytes);
        CHECK(output.open(QIODevice::WriteOnly));
        CHECK(ReportBundle::archive(merged, output, &error, true));
        CHECK(bytes.contains("original-visit") && bytes.contains("from-peer") && bytes.contains("server_only_photos"));
        CHECK(bytes.contains(QStringLiteral("Ação Âmbar / East").toUtf8()) && bytes.contains("fotografias/"));
        CHECK(!bytes.contains("%PDF-"));

        const QJsonObject peer{{"id", "peer-report"}, {"owner_id", "other-tech"}};
        const QJsonObject item{{"id", "original-visit"}, {"contract_id", client.m_contract},
                               {"target", local["charger_id"]}, {"state", "pending"},
                               {"available", true}, {"drafts", QJsonArray{peer}}};
        client.m_orders = QJsonArray{QJsonObject{{"id", "order"}, {"started", true}, {"items", QJsonArray{item}}}};
        CHECK(client.localOrderDrafts().value("original-visit").toMap().value("id") == id);
        CHECK(client.prepareOrderReport("order", "original-visit") == "peer-report");
        CHECK(client.prepareOrderReport("order", "original-visit", id) == id);
        CHECK(client.prepareOrderReport("order", "original-visit", "unrelated-uuid") == "!");
        return true;
    }
    static bool pendingSyncStatus(const QString &root) {
        Lem client(root);
        client.demo();
        CHECK(client.flushEdits());
        client.m_server = "http://127.0.0.1:1";
        client.m_token = "isolated-test-session";
        client.m_user["role"] = "tech";
        CHECK(QDir().mkpath(client.cacheDir()));

        // One 423 suspends the entire contract, including an already uploaded report.
        auto draft = client.m_current;
        const auto id = draft["id"].toString();
        draft["dirty"] = true;
        draft["contract_id"] = client.m_contract;
        draft.remove("_defer_photo_sync");
        auto clean = draft;
        clean["id"] = "cached";
        clean["dirty"] = false;
        clean["revision"] = 1;
        client.m_current = draft;
        client.m_reports = {{id, draft}, {"cached", clean}};
        client.m_syncReport = id;
        client.m_syncIds = {id};
        client.m_syncing = true;
        client.syncFailed(423, "Contrato em eliminação");
        CHECK(!client.syncing() && client.pendingCount() == 1);
        CHECK(client.m_syncConflicts.size() == 2);
        CHECK(client.syncState() == "1 report precisa de atenção");

        // A separate validation failure blocks only the revision that was rejected.
        auto other = draft;
        other["id"] = "second";
        other["contract_id"] = "active";
        other["_edit_seq"] = 3;
        client.m_reports["second"] = other;
        client.m_syncConflicts.insert("second", 3);
        CHECK(client.pendingCount() == 2 && client.syncState() == "2 reports precisam de atenção");
        other["_edit_seq"] = 4;
        other["_order_start_retry_at"] = QDateTime::currentMSecsSinceEpoch() + 30000;
        client.m_reports["second"] = other;
        client.m_syncing = true;
        client.m_syncIds = {"cached"};
        client.syncNext(1);
        CHECK(client.message().startsWith("1 report precisa de atenção"));
        CHECK(client.message().contains("A aguardar o início da ordem"));
        CHECK(client.m_syncConflicts.size() == 3);

        client.status("Catálogo atualizado.");
        CHECK(client.syncState().contains("A aguardar o início da ordem"));
        other.remove("_order_start_retry_at");
        other["_defer_photo_sync"] = true;
        client.m_reports["second"] = other;
        CHECK(!client.syncState().contains("início da ordem"));
        CHECK(client.syncState().contains("envio ao sair ou concluir o report"));

        // Old guards alone cannot turn an empty queue into an upload warning.
        client.m_reports.remove(id);
        client.m_reports.remove("second");
        client.m_current = {};
        client.m_syncing = true;
        client.syncNext(0);
        CHECK(client.pendingCount() == 0 && client.syncState() == "Sem envios pendentes");
        CHECK(client.message() == "Todos os envios confirmados pelo servidor");

        // A later edit invalidates the previous batch's all-clear, not unrelated notices.
        client.m_reports["second"] = other;
        CHECK(client.pendingCount() == 1);
        CHECK(client.message() == client.syncState());
        CHECK(client.message().contains("envio ao sair ou concluir o report"));
        client.status("Aviso de gravação · Âncora / Field");
        CHECK(client.message() == "Aviso de gravação · Âncora / Field");
        return true;
    }

    static bool rejectedClosure(const QString &root, int code) {
        Lem client(root); client.demo();
        client.answer("MAN.14", "600 MΩ", "Medição preservada após atualização");
        CHECK(client.flushEdits());
        auto report = client.m_current;
        report["status"] = "closed";
        // The temporary frozen-upload marker must not survive a rejected
        // closure; otherwise correctionAllowed() disables every editing action.
        auto schema = report["template"].toObject();
        schema["frozen_upload"] = true;
        report["template"] = schema;
        const auto payload = report["payload"];
        const auto photos = report["photos"];
        client.m_current = report; client.m_reports[report["id"].toString()] = report;
        client.m_syncReport = report["id"].toString(); client.m_syncing = true;
        client.syncFailed(code, code == 413 ? "Report demasiado grande" : "MAN.14: falta fotografia");
        CHECK(client.m_current["status"] == "draft" && client.m_current["dirty"].toBool());
        CHECK(!client.m_current["template"].toObject().contains("frozen_upload"));
        CHECK(client.correctionAllowed(client.m_current));
        CHECK(client.m_current["payload"] == payload && client.m_current["photos"] == photos);
        Lem restored(root); restored.demo(); restored.openReport("", report["id"].toString());
        CHECK(restored.m_current["status"] == "draft" && restored.m_current["payload"] == payload);
        return true;
    }

    static bool queuedTransferService(const QString &root) {
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        Lem client(root);
        client.demo();
        client.net.setProxy(QNetworkProxy::NoProxy);
        client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
        client.m_token = "isolated-test-session";
        const auto imagePath = root + "/photo.png";
        QImage photo(40, 30, QImage::Format_RGB32);
        photo.fill(Qt::cyan);
        CHECK(photo.save(imagePath));
        client.attach("EST.01", QUrl::fromLocalFile(imagePath));
        CHECK(client.m_current["_defer_photo_sync"].toBool());

        // The Android bridge must observe the request while Lem is visible.
        // Locking the phone before the timer fires prevents a later start.
        bool requested = false;
        QObject observer;
        QObject::connect(&client, &Lem::changed, &observer, [&] {
            requested = client.needsTransferService();
        });
        readRequests(server, [](QTcpSocket *socket, const QByteArray &) {
            reply(socket, "503 Service Unavailable", {});
        });
        client.reportSyncBoundary();
        CHECK(client.m_autoSync.isActive() && requested);
        CHECK(await([&] { return client.m_retryNotBefore > 0; }));
        CHECK(!requested && !client.needsTransferService() && client.pendingCount() == 1);

        // The former route can recover after a busy server has already replied.
        // Only a transport failure may shorten this automatic retry delay.
        if (auto info = QNetworkInformation::instance()) {
            const auto deadline = client.m_retryNotBefore;
            info->transportMediumChanged(QNetworkInformation::TransportMedium::Cellular);
            info->reachabilityChanged(QNetworkInformation::Reachability::Online);
            CHECK(client.m_retryNotBefore == deadline && client.m_autoSync.remainingTime() > 10000);
        }

        // A report exit during network backoff must not hold the CPU awake.
        client.answer("FIN.03", "", QStringLiteral("Ligação Âncora / inspected"));
        client.reportSyncBoundary();
        CHECK(client.m_autoSync.remainingTime() > 10000 && !client.needsTransferService());

        // Explicit Sync is available during a local import. Preserve the newer
        // attachment's hold and release protection when the receive pass ends.
        client.attachMany("EST.01", {QUrl::fromLocalFile(imagePath)});
        CHECK(client.attachingFiles() && !client.busy() && !requested);
        client.sync();
        CHECK(requested && client.m_autoSync.isActive());
        CHECK(await([&] { return !client.attachingFiles(); }));
        CHECK(client.m_current["_defer_photo_sync"].toBool());
        bool serviceWhileLocked = requested;
        bool protectedRefresh = false;
        QObject::connect(&client, &Lem::changed, &observer, [&] {
            // Once dropped, a background activity cannot restart the service.
            serviceWhileLocked &= client.needsTransferService();
            if (client.refreshing()) protectedRefresh = serviceWhileLocked;
        });
        client.m_autoSync.start(1);
        CHECK(await([&] { return !client.m_manualSyncRequested && !client.refreshing(); }));
        CHECK(protectedRefresh && !serviceWhileLocked);
        CHECK(!requested && !client.needsTransferService() && client.pendingCount() == 1);
        return true;
    }

    static bool queuedSyncWhileRefreshing(const QString &root) {
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        Lem client(root);
        client.demo();
        client.net.setProxy(QNetworkProxy::NoProxy);
        client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
        client.m_token = "isolated-test-session";
        client.answer("FIN.03", "", QStringLiteral("Ligação Âncora / inspected"));
        const auto firstId = client.m_current["id"].toString();
        const QString secondId = "00000000-0000-4000-8000-000000000002";
        auto second = client.m_current;
        second["id"] = secondId;
        client.m_reports[secondId] = second;
        QStringList writes;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
            if (request.startsWith("GET /api/reports/")) {
                reply(socket, "200 OK", {{"exists", false}});
            } else if (request.startsWith("PUT /api/reports/")) {
                const auto id = QUrl::fromEncoded(request.split(' ').value(1)).fileName();
                writes.append(id);
                auto remote = client.m_reports.value(id).toObject();
                remote["revision"] = 1;
                reply(socket, "200 OK", remote);
            } else {
                reply(socket, "503 Service Unavailable", {});
            }
        });
        // A catalogue refresh can keep a manual sync queued while the technician
        // continues typing. Only the unchanged report is ready to leave the device.
        client.refresh();
        CHECK(client.refreshing() && !client.busy() && !client.syncing());
        client.m_retryNotBefore = QDateTime::currentMSecsSinceEpoch() + 300000;
        client.sync();
        CHECK(client.m_manualSyncRequested);
        const auto delay = client.m_autoSync.remainingTime();
        qInfo() << "Queued manual sync delay (ms)" << delay;
        CHECK(delay > 0 && delay < 5000);
        const auto later = QStringLiteral("Reavaliação / work in progress");
        client.answer("FIN.03", "", later);
        CHECK(client.flushEdits());
        CHECK(await([&] { return !client.refreshing(); }));
        client.startSync(false);
        CHECK(await([&] { return !client.syncing() && !client.refreshing(); }));
        qInfo() << "Delayed manual sync" << writes << "pending" << client.pendingCount();
        CHECK(writes == QStringList{secondId} && client.pendingCount() == 1);
        CHECK(client.m_current["_defer_photo_sync"].toBool());
        CHECK(client.m_current["payload"].toObject()["answers"].toObject()["FIN.03"].toObject()["notes"] == later);
        client.sync();
        CHECK(await([&] { return !client.syncing() && !client.refreshing(); }));
        CHECK(writes.size() == 2 && writes.last() == firstId && client.pendingCount() == 0);
        return true;
    }

    static bool retryAfterHandover(const QString &root) {
        Lem client(root);
        client.demo();
        auto info = QNetworkInformation::instance();
        if (!info) {
            qInfo() << "Network information unavailable on this platform";
            return true;
        }
        client.m_server = "http://127.0.0.1";
        client.m_token = "isolated-test-session";
        client.answer("FIN.03", "", QStringLiteral("Ligação Âncora / inspected"));
        const auto id = client.m_current["id"].toString();
        CHECK(client.releasePhotoSync(id));
        CHECK(client.pendingCount() == 1);

        // A late error on the former route must not override a reconnect
        // signal, even if a series of failures has reached maximum backoff.
        const auto medium = QNetworkInformation::TransportMedium::Cellular;
        for (const auto &event : {QString("online"), QString("cellular"), QString("late"), QString("server")}) {
            client.m_autoSync.stop();
            client.m_syncing = true;
            client.m_retrySeconds = 600;
            client.m_routeChangedDuringRequest = false;
            client.m_waitingForRoute = false;
            client.m_resumingUploads = false;
            if (event == "online")
                info->reachabilityChanged(QNetworkInformation::Reachability::Online);
            else if (event != "late")
                info->transportMediumChanged(medium);
            client.syncFailed(event == "server" ? 504 : 0, "Connection closed");
            if (event == "late") {
                CHECK(client.m_autoSync.remainingTime() > 500000);
                info->transportMediumChanged(medium);
            }
            const auto delay = client.m_autoSync.remainingTime();
            CHECK(event == "server" ? delay > 500000 : delay > 0 && delay < 5000);
            CHECK(client.pendingCount() == 1);
            if (event == "online" || event == "cellular")
                CHECK(client.needsTransferService());
        }
        return true;
    }

    static bool retryInterruptedQueue(const QString &root) {
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        Lem client(root);
        client.demo();
        client.net.setProxy(QNetworkProxy::NoProxy);
        client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
        client.m_token = "isolated-test-session";
        const auto initial = client.m_current;
        client.answer("FIN.03", "", QStringLiteral("Ligação Âncora / inspected"));
        CHECK(client.flushEdits());
        auto second = client.m_current;
        second["revision"] = 1;
        second["dirty"] = true;
        second.remove("_defer_photo_sync");
        const auto secondId = second["id"].toString();
        auto pending = initial;
        const QString firstId = "00000000-0000-4000-8000-000000000001";
        pending["id"] = firstId;
        pending["revision"] = 1;
        client.m_current = pending;
        client.m_reports = {{firstId, pending}, {secondId, second}};
        QImage photo(32, 24, QImage::Format_RGB32);
        photo.fill(Qt::blue);
        CHECK(photo.save(root + "/pending.png"));
        CHECK(client.attachToReport(firstId, "FIN.03", QUrl::fromLocalFile(root + "/pending.png")));
        CHECK(client.releasePhotoSync(firstId));
        const auto bytes = read(root + "/pending.png");
        const auto digest = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        const auto photoId = client.m_current["photos"].toArray().first().toObject()["id"].toString();
        auto other = initial;
        other["revision"] = 1;
        int uploads = 0;
        int writes = 0;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
            const auto path = QUrl::fromEncoded(request.split(' ').value(1));
            const auto id = path.fileName();
            if (request.startsWith("GET ") && (id == firstId || id == secondId)) {
                reply(socket, "200 OK", id == firstId ? pending : other);
            } else if (request.startsWith("PUT ") && id == photoId && request.contains(bytes)) {
                // Only this upload times out. The same connection can carry small report edits.
                if (++uploads <= 2)
                    reply(socket, "504 Gateway Timeout", {});
                else if (uploads == 3)
                    reply(socket, "200 OK", {{"id", photoId}, {"digest", QString(64, 'a')}});
                else
                    reply(socket, "200 OK", {{"id", photoId}, {"digest", digest}});
            } else if (request.startsWith("PUT ") && id == secondId) {
                ++writes;
                const auto body = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object();
                other["payload"] = body["payload"];
                other["revision"] = 2;
                reply(socket, "200 OK", other);
            } else {
                reply(socket, "404 Not Found", {});
            }
        });
        for (int attempt = 1; attempt <= 4; ++attempt) {
            client.sync();
            CHECK(await([&] { return !client.m_syncing; }));
            CHECK(uploads == attempt);
            if (attempt == 3) {
                // A stale receipt for the right ID but different bytes must not
                // clear the pending upload or replace the local evidence.
                const auto pendingPhoto = client.m_current["photos"].toArray().first().toObject();
                CHECK(!pendingPhoto["uploaded"].toBool() && client.pendingCount() == 1);
                CHECK(read(QUrl(pendingPhoto["path"].toString()).toLocalFile()) == bytes);
            }
            if (attempt < 4)
                CHECK(client.m_retryNotBefore > QDateTime::currentMSecsSinceEpoch());
            if (attempt == 2) {
                CHECK(writes == 1 && other["payload"] == second["payload"]);
                CHECK(client.pendingCount() == 1 && client.m_reports.value(firstId).toObject()["dirty"].toBool());
            }
        }
        CHECK(client.pendingCount() == 0 && writes == 1);
        CHECK(client.m_current["photos"].toArray().first().toObject()["digest"] == digest);
        return true;
    }

    static bool evidenceSync(const QString &root) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        for (const auto &status : {QByteArray("200 OK"), QByteArray("410 Gone")}) {
            QTcpServer server;
            CHECK(server.listen(QHostAddress::LocalHost));
            const auto path = root + "/" + QString::fromLatin1(status.left(3));
            Lem client(path);
            client.demo();
            const auto url = QString("http://127.0.0.1:%1").arg(server.serverPort());
            client.m_server = url;
            client.m_token = "isolated-test-session";
            const auto observation = QStringLiteral("Ação na Âncora / offline inspection");
            client.answer("FIN.03", "", observation);
            QImage image(32, 24, QImage::Format_RGB32);
            image.fill(Qt::green);
            CHECK(image.save(path + "/inspection.png"));
            client.attach("FIN.03", QUrl::fromLocalFile(path + "/inspection.png"));
            CHECK(await([&] { return !client.attachingFiles(); }));
            auto report = client.m_current;
            report["revision"] = 1;
            CHECK(client.checkpointReport(report, "Fixture checkpoint failed"));
            const auto id = report["id"].toString();
            const auto photo = report["photos"].toArray().first().toObject();
            const auto filename = QUrl(photo["path"].toString()).toLocalFile();
            const auto original = read(filename);
            CHECK(!original.isEmpty());
            QTcpSocket *upload = nullptr;
            readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
                if (request.startsWith("PUT ") && request.contains(original))
                    upload = socket;
            });
            client.m_syncReport = id;
            client.m_syncIds = {id};
            client.m_syncing = true;
            client.syncPhotos(0, report, 0);
            CHECK(await([&] { return upload != nullptr; }));
            CHECK(client.forgetReport(id, true));
            const auto recoveryId = client.m_current["id"].toString();
            CHECK(recoveryId != id && read(filename) == original);
            if (status.startsWith("200")) {
                const auto digest = QCryptographicHash::hash(original, QCryptographicHash::Sha256);
                reply(upload, status, {{"id", photo["id"]}, {"digest", QString::fromLatin1(digest.toHex())}});
            } else
                reply(upload, status, {{"detail", "Report apagado"}});
            CHECK(await([&] { return !client.m_syncing; }));
            Lem restored(path);
            restored.m_server = url;
            restored.m_user = client.m_user;
            restored.loadUser();
            const auto recovered = restored.m_reports.value(recoveryId).toObject();
            CHECK(restored.m_deletedReports.contains(id) && !restored.m_reports.contains(id));
            CHECK(recovered["payload"] == report["payload"] && recovered["photos"] == report["photos"]);
            CHECK(read(filename) == original);
        }
        return true;
    }
    static bool firstUploadOrder(const QString &root) {
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        Lem client(root);
        client.demo();
        client.net.setProxy(QNetworkProxy::NoProxy);
        client.m_server = QString("http://127.0.0.1:%1").arg(server.serverPort());
        client.m_token = "isolated-test-session";
        for (const auto &name : {QStringLiteral("Âncora-antes"), QStringLiteral("São João-after")}) {
            QImage image(32, 24, QImage::Format_RGB32);
            image.fill(Qt::cyan);
            const auto path = root + "/" + name + ".png";
            CHECK(image.save(path));
            client.attach("FIN.03", QUrl::fromLocalFile(path));
            CHECK(await([&] { return !client.attachingFiles(); }));
        }
        const auto photos = client.m_current["photos"].toArray();
        CHECK(photos.size() == 2);
        const auto previous = photos.last().toObject()["id"].toString();
        client.rotatePhoto(previous);
        CHECK(wait(client));
        auto report = client.m_current;
        const auto first = photos.first().toObject()["id"].toString();
        const auto second = report["photos"].toArray().last().toObject()["id"].toString();
        CHECK(second != previous);

        // The report itself was accepted, but neither attachment has reached the server.
        report["revision"] = 1;
        CHECK(client.checkpointReport(report, "Fixture checkpoint failed"));
        QStringList uploads;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
            const auto path = QUrl::fromEncoded(request.split(' ').value(1));
            const auto id = path.fileName();
            if (request.startsWith("DELETE ") && id == previous) {
                reply(socket, "200 OK", {{"id", id}, {"deleted", true}, {"revision", 1}});
            } else if (request.startsWith("PUT ") && !request.contains("name=\"replaces_id\"")) {
                uploads.append(id);
                const auto index = id == first ? 0 : 1;
                const auto photo = report["photos"].toArray().at(index).toObject();
                const auto bytes = read(QUrl(photo["path"].toString()).toLocalFile());
                const auto digest = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
                reply(socket, "200 OK", {{"id", id}, {"digest", QString::fromLatin1(digest.toHex())}});
            } else {
                reply(socket, "400 Bad Request", {});
            }
        });
        client.m_syncReport = report["id"].toString();
        client.m_syncIds = {client.m_syncReport};
        // A partial copy on disk must not consume this attachment's ID.
        // After restoring the file, the same queue should upload in order.
        const auto firstPhoto = photos.first().toObject();
        const auto firstPath = QUrl(firstPhoto["path"].toString()).toLocalFile();
        const auto fullImage = read(firstPath);
        CHECK(write(firstPath, fullImage.chopped(1)));
        client.m_syncing = true;
        client.syncPhotos(0, report, 0);
        CHECK(await([&] { return !client.m_syncing; }));
        CHECK(uploads.isEmpty() && client.m_current["dirty"].toBool());
        CHECK(!client.m_current["photos"].toArray().first().toObject()["uploaded"].toBool());
        CHECK(write(firstPath, fullImage));
        client.m_syncConflicts.clear();
        client.m_syncReport = report["id"].toString();
        client.m_syncIds = {client.m_syncReport};
        client.m_syncing = true;
        client.syncPhotos(0, client.m_current, 0);
        CHECK(await([&] { return !client.m_syncing; }));
        CHECK(uploads.size() == 2);
        CHECK(uploads.first() == first && uploads.last() == second);
        return true;
    }

    static bool replacementSync(const QString &root) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        for (const auto &scenario : {QString("acknowledged"), QString("lost"), QString("legacy"),
                                     QString("independent"), QString("older-server")}) {
            const bool independent = scenario == "independent";
            const bool lostReply = scenario == "lost" || independent || scenario == "older-server";
            const bool legacy = scenario == "legacy";
            QTcpServer server;
            CHECK(server.listen(QHostAddress::LocalHost));
            const auto url = QString("http://127.0.0.1:%1").arg(server.serverPort());
            const auto path = root + "/" + scenario;
            Lem client(path);
            client.demo();
            client.m_server = url;
            client.m_token = "isolated-test-session";
            QImage image(32, 24, QImage::Format_RGB32);
            image.fill(Qt::cyan);
            CHECK(image.save(path + "/rotate.png"));
            client.attach("FIN.03", QUrl::fromLocalFile(path + "/rotate.png"));
            CHECK(await([&] { return !client.attachingFiles(); }));
            auto remote = client.m_current;
            remote["revision"] = 1;
            remote["dirty"] = false;
            auto original = remote["photos"].toArray().first().toObject();
            original["uploaded"] = true;
            remote["photos"] = QJsonArray{original};
            CHECK(client.checkpointReport(remote, "Fixture checkpoint failed"));
            const auto id = remote["id"].toString();
            client.rotatePhoto(original["id"].toString());
            CHECK(wait(client));
            auto replacement = client.m_current["photos"].toArray().first().toObject();
            if (legacy) {
                // A 0.9.1 journal paired neither ID. Failed upload must leave
                // the acknowledged original untouched, even after upgrading.
                replacement.remove("_replaces_photo_ids");
                auto pending = client.m_current;
                pending["photos"] = QJsonArray{replacement};
                CHECK(client.checkpointReport(pending, "Fixture checkpoint failed"));
            }
            const auto replacementPath = QUrl(replacement["path"].toString()).toLocalFile();
            CHECK(QImage(replacementPath).size() == QSize(24, 32));
            const auto bytes = read(replacementPath);
            const auto digest = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
            int replacements = 0;
            int unexpectedWrites = 0;
            const auto reportPath = "/api/reports/" + id.toUtf8();
            readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
                if (request.startsWith("GET " + reportPath + " ") ||
                    request.startsWith("GET " + reportPath + "?include_stored_payload=true ")) {
                    reply(socket, "200 OK", remote);
                } else if (request.startsWith("PUT " + reportPath + "/photos/" +
                                              replacement["id"].toString().toUtf8() + " ") &&
                           request.contains(bytes)) {
                    const bool paired = request.contains("name=\"replaces_id\"") &&
                                        request.contains(original["id"].toString().toUtf8());
                    if (paired == legacy) ++unexpectedWrites;
                    ++replacements;
                    if (legacy) {
                        reply(socket, "413 Content Too Large", {});
                        return;
                    }
                    auto metadata = replacement;
                    metadata["digest"] = digest;
                    metadata.remove("path");
                    remote["photos"] = QJsonArray{metadata};
                    remote["revision"] = 2;
                    // A separate upload of the same file and a peer's DELETE
                    // can produce exactly this manifest without replacing it.
                    if (scenario != "older-server")
                        remote["last_revision_replaced_photo"] = !independent;
                    if (lostReply)
                        reply(socket, "503 Service Unavailable", {});
                    else
                        reply(socket, "200 OK", {{"id", metadata["id"]}, {"digest", digest},
                                                 {"replaced_id", original["id"]}, {"revision", 2}});
                } else {
                    ++unexpectedWrites;
                    reply(socket, "404 Not Found", {});
                }
            });
            CHECK(client.releasePhotoSync(id));
            client.m_syncIds = {id};
            client.m_syncing = true;
            client.syncNext(0);
            CHECK(await([&] { return !client.m_syncing; }));
            qInfo() << scenario << replacements << unexpectedWrites << client.m_message;
            CHECK(client.m_current["dirty"].toBool() == (lostReply || legacy));
            Lem restored(path);
            restored.m_server = url;
            restored.m_user = client.m_user;
            restored.m_token = client.m_token;
            restored.loadUser();
            if (lostReply) {
                restored.m_syncIds = {id};
                restored.m_syncing = true;
                restored.syncNext(0);
                CHECK(await([&] { return !restored.m_syncing; }));
            }
            const auto saved = restored.m_reports.value(id).toObject();
            CHECK(replacements == 1 && unexpectedWrites == 0);
            if (independent) {
                CHECK(saved["revision"] == QJsonValue(1) && saved["dirty"].toBool() && saved["_conflict"].toBool());
                CHECK(saved["_inflight_photo_replacement"].toObject()["replacement"] == replacement["id"]);
                CHECK(saved["deleted_photos"].toArray().contains(original["id"]));
                CHECK(read(replacementPath) == bytes);
                continue;
            }
            if (legacy) {
                CHECK(saved["revision"] == QJsonValue(1) && saved["dirty"].toBool());
                CHECK(remote["photos"].toArray().first().toObject()["id"] == original["id"]);
                CHECK(read(replacementPath) == bytes);
                continue;
            }
            CHECK(saved["revision"] == QJsonValue(2) && !saved["dirty"].toBool());
            CHECK(!saved.contains("_inflight_photo_replacement") && saved["deleted_photos"].toArray().isEmpty());
            const auto savedPhoto = saved["photos"].toArray().first().toObject();
            CHECK(savedPhoto["uploaded"].toBool() && savedPhoto["digest"] == digest && read(replacementPath) == bytes);
        }
        return true;
    }
    static bool cancelledCorrection(const QString &root) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        Lem client(root);
        client.demo();
        CHECK(client.flushEdits());
        client.m_autoSync.stop();
        client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
        client.m_token = "isolated-test-session";
        CHECK(QDir().mkpath(client.cacheDir()));

        auto local = client.m_current;
        const auto id = local["id"].toString();
        local["revision"] = 7;
        local["status"] = "closed";
        local["dirty"] = false;
        local.remove("_defer_photo_sync");
        client.m_current = local;
        client.m_reports = QJsonObject{{id, local}};
        client.m_user["role"] = "admin";
        if (!client.desktopCorrections()) return true;
        QStringList requests;
        QList<QByteArray> lookups;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
            if (request.startsWith("GET ")) {
                lookups.append(request);
                if (lookups.size() == 1)
                    reply(socket, "503 Service Unavailable", {});
                else if (lookups.size() == 2)
                    reply(socket, "200 OK", {{"exists", true}});
                else
                    reply(socket, "410 Gone", {{"detail", "Report apagado definitivamente"}});
                return;
            }
            const auto body = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object();
            requests.append(body["id"].toString());
            if (requests.size() == 1 || requests.size() == 5)
                reply(socket, "503 Service Unavailable", {});
            else
                reply(socket, "409 Conflict", {{"detail", "Este identificador já pertence a outra operação"}});
        });

        // A loses the reply. A failed lookup or a still-live copy must
        // retain the same ID. B then cancels this specific working copy.
        for (int attempt = 1; attempt <= 4; ++attempt) {
            client.beginReportCorrection();
            CHECK(await([&] { return !client.busy(); }));
            CHECK(requests.size() == attempt && !requests.last().isEmpty() && requests.last() == requests.first());
            if (attempt < 4)
                CHECK(client.m_current["_correction_request_id"] == requests.first());
        }
        CHECK(lookups.size() == 3);
        for (const auto &lookup : lookups)
            CHECK(lookup.startsWith("GET /api/reports/" + requests.first().toUtf8() + "/exists "));
        CHECK(client.m_current == local && client.m_reports.value(id) == local);

        Lem restarted(root);
        restarted.m_server = client.m_server;
        restarted.m_user = client.m_user;
        restarted.m_token = client.m_token;
        restarted.loadUser();
        restarted.m_current = restarted.m_reports.value(id).toObject();
        CHECK(restarted.m_current == local);
        restarted.beginReportCorrection();
        CHECK(await([&] { return !restarted.busy(); }));
        CHECK(requests.size() == 5 && !requests.last().isEmpty() && requests.last() != requests.first());
        return true;
    }

    static bool revisionRestore(const QString &root) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        Lem client(root);
        client.demo();
        CHECK(client.flushEdits());
        client.m_autoSync.stop();
        client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
        client.m_token = "isolated-test-session";
        CHECK(QDir().mkpath(client.cacheDir()));

        auto local = client.m_current;
        const auto id = local["id"].toString();
        local["revision"] = 7;
        local["status"] = "closed";
        local["dirty"] = false;
        local.remove("_defer_photo_sync");
        client.m_current = local;
        client.m_reports = QJsonObject{{id, local}};
        client.m_user["role"] = "admin";
        auto restored = local;
        restored["revision"] = 8;
        auto schema = restored["template"].toObject();
        schema["version"] = 9;
        restored["template"] = schema;
        const QJsonObject notes{{"notes", QStringLiteral("Ângela — inspeção João / Field")}};
        restored["payload"] = QJsonObject{{"answers", QJsonObject{{"FIN.03", notes}}}};

        QList<QByteArray> requests;
        QList<QByteArray> comparisons;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
            if (request.startsWith("GET ")) {
                comparisons.append(request);
                if (comparisons.size() == 1)
                    reply(socket, "404 Not Found", {{"detail", "Revisão inexistente"}});
                else
                    reply(socket, "200 OK", {{"before", 1}, {"after", 3}, {"revision", 7},
                                             {"changes", QJsonArray{notes}}});
                return;
            }
            requests.append(request);
            if (requests.size() == 1)
                reply(socket, "409 Conflict", {{"detail", "Conclua a correção."}});
            else
                reply(socket, "200 OK", restored);
        });
        QStringList results;
        QObject::connect(&client, &Lem::adminReportResult, &client,
                         [&](const QString &message) { results.append(message); });
        if (!client.desktopCorrections()) {
            client.restoreReportRevision(id, 7, 1);
            CHECK(!client.busy() && requests.isEmpty() && !results.isEmpty() && !results.last().isEmpty());
            return true;
        }
        // Previewing history must never replace a report in either local cache.
        QVariantMap preview;
        QStringList errors;
        QObject::connect(&client, &Lem::revisionComparisonReady, &client,
                         [&](const QString &, int, int, const QVariantMap &data, const QString &error) {
                             preview = data;
                             errors.append(error);
                         });
        client.compareReportRevisions(id, 1, 1);
        CHECK(!client.busy() && comparisons.isEmpty() && errors.size() == 1 && !errors.last().isEmpty());
        client.compareReportRevisions(id, 1, 3);
        CHECK(await([&] { return errors.size() == 2; }));
        CHECK(!errors.last().isEmpty() && client.m_current == local);
        client.compareReportRevisions(id, 1, 3);
        CHECK(await([&] { return errors.size() == 3; }));
        CHECK(errors.last().isEmpty() && comparisons.size() == 2 && requests.isEmpty());
        CHECK(comparisons.last().startsWith("GET /api/reports/" + id.toUtf8() + "/revisions/1/compare/3 "));
        CHECK(preview["changes"].toList().first().toMap() == notes.toVariantMap());
        CHECK(client.m_current == local && client.m_reports[id] == local);
        client.restoreReportRevision(id, 6, 1);
        CHECK(!client.busy() && requests.isEmpty() && !results.isEmpty() && !results.last().isEmpty());
        client.restoreReportRevision(id, 7, 1);
        CHECK(await([&] { return !client.busy(); }));
        CHECK(results.last() == "Conclua a correção." && client.m_current == local);
        client.restoreReportRevision(id, 7, 1);
        CHECK(await([&] { return !client.busy(); }));
        CHECK(requests.size() == 2 && results.last().isEmpty());
        const auto expected = "POST /api/reports/" + id.toUtf8() + "/revisions/1/restore ";
        const QJsonObject body{{"base_revision", 7}};
        for (const auto &request : requests) {
            CHECK(request.startsWith(expected));
            CHECK(QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object() == body);
        }
        CHECK(client.m_current["revision"] == 8 && client.m_template == schema);
        CHECK(client.m_current["payload"] == restored["payload"]);
        CHECK(!client.m_current["dirty"].toBool());
        Lem reopened(root);
        reopened.m_server = client.m_server;
        reopened.m_user = client.m_user;
        reopened.loadUser();
        const auto saved = reopened.m_reports[id].toObject();
        CHECK(saved["revision"] == 8 && saved["template"] == schema && saved["payload"] == restored["payload"]);
        return true;
    }

    static bool offlineRetirement(const QString &root) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        for (const auto &scenario : {QString("accepted"), QString("both"), QString("retry"), QString("value"),
                                     QString("partial"), QString("edited"), QString("closed")}) {
            QTcpServer server;
            CHECK(server.listen(QHostAddress::LocalHost));
            const auto url = QString("http://127.0.0.1:%1").arg(server.serverPort());
            const auto path = root + "/" + scenario;
            Lem client(path);
            client.demo();
            client.m_server = url;
            client.m_token = "isolated-test-session";
            client.m_autoSync.stop();
            QImage image(32, 24, QImage::Format_RGB32);
            image.fill(Qt::cyan);
            CHECK(image.save(path + "/local.png"));
            client.attach("EST.18", QUrl::fromLocalFile(path + "/local.png"));
            CHECK(await([&] { return !client.attachingFiles(); }));
            CHECK(client.flushEdits());
            auto report = client.m_current;
            const auto id = report["id"].toString();
            auto photo = report["photos"].toArray().first().toObject();
            const auto filename = QUrl(photo["path"].toString()).toLocalFile();
            const auto bytes = read(filename);
            CHECK(!bytes.isEmpty());
            const auto digest = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
            photo["checkpoint"] = "EST.10";
            report["photos"] = QJsonArray{photo};
            report["revision"] = 1;
            report["dirty"] = true;
            report.remove("_defer_photo_sync");
            auto schema = report["template"].toObject();
            schema["version"] = 6;
            const QJsonArray items{QJsonObject{{"id", "EST.10"}}, QJsonObject{{"id", "EST.18"}}};
            const QJsonArray maintenance{QJsonObject{{"id", "MAN.21"}}, QJsonObject{{"id", "MAN.22"}}};
            schema["sections"] = QJsonArray{QJsonObject{{"id", "EST"}, {"items", items}},
                                            QJsonObject{{"id", "MAN"}, {"items", maintenance}}};
            report["template"] = schema;
            const QString note = QStringLiteral("Ângela — ligação / field\nSão João");
            const auto payload = [&scenario](QString notes, QString value) {
                const QJsonObject former{{"value", value}, {"notes", notes}};
                const QJsonObject general{{"value", "NA"}, {"notes", "Anterior / Original"}};
                QJsonObject answers{{"EST.10", former}, {"EST.18", general}};
                if (scenario == "both") {
                    // MAN.21 is archived only when the old general field already has another answer.
                    answers["MAN.21"] = QJsonObject{{"value", ""}, {"notes", "MAN " + notes}};
                    answers["MAN.22"] = general;
                }
                return QJsonObject{{"answers", answers}};
            };
            auto remote = report;
            remote["photos"] = QJsonArray{};
            remote["payload"] = payload("Limpeza antiga", "NOK");
            remote = Checklist::correctedDraft(remote);
            const auto archive = remote["payload"].toObject().value("retired_answers");
            CHECK(archive.isObject());
            report["payload"] = payload(note, scenario == "value" ? "OK" : "NOK");
            if (scenario == "closed") {
                report = Checklist::correctedDraft(report);
                report["status"] = "closed";
                report["offline_photos"] = true;
            } else if (scenario == "partial") {
                report = Checklist::correctedDraft(report);
                auto data = report["payload"].toObject();
                data["answers"] = QJsonObject{{"EST.18", QJsonObject{{"notes", note.chopped(1)}}}};
                report["payload"] = data;
            }
            CHECK(client.checkpointReport(report, "Fixture checkpoint failed"));

            int puts = 0, uploads = 0;
            readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
                if (request.startsWith("GET ")) {
                    reply(socket, "200 OK", remote);
                } else if (request.contains("/photos/")) {
                    if (request.contains("EST.18") && request.contains(bytes)) ++uploads;
                    const QJsonObject ack{{"id", photo["id"]}, {"digest", digest}, {"checkpoint", "EST.18"}};
                    remote["photos"] = QJsonArray{ack};
                    reply(socket, "200 OK", ack);
                } else {
                    ++puts;
                    const auto body = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object();
                    if (body["payload"].toObject()["retired_answers"] != archive) {
                        reply(socket, "422 Unprocessable Entity", {});
                        return;
                    }
                    remote["payload"] = body["payload"];
                    remote["status"] = body["status"];
                    remote["revision"] = remote["revision"].toInt() + 1;
                    if (scenario == "retry")
                        reply(socket, "503 Service Unavailable", {});
                    else
                        reply(socket, "200 OK", remote);
                }
            });
            const auto sync = [&] {
                Lem upgraded(path);
                upgraded.m_server = url;
                upgraded.m_user = client.m_user;
                upgraded.m_token = client.m_token;
                upgraded.loadUser();
                upgraded.m_autoSync.stop();
                upgraded.m_syncIds = {id};
                upgraded.m_syncing = true;
                upgraded.syncNext(0);
                if (scenario == "edited") {
                    upgraded.m_current = upgraded.m_reports.value(id).toObject();
                    upgraded.m_template = upgraded.m_current["template"].toObject();
                    upgraded.answer("EST.18", "NA", "Anterior / Original\n" + note + "\nMais / Later");
                }
                CHECK(await([&] { return !upgraded.m_syncing; }));
                qInfo() << scenario << puts << uploads << upgraded.m_message;
                return true;
            };
            CHECK(sync());
            if (scenario == "retry") {
                CHECK(puts == 1 && uploads == 0);
                CHECK(sync());
            }
            Lem restored(path);
            restored.m_server = url;
            restored.m_user = client.m_user;
            restored.loadUser();
            const auto saved = restored.m_reports.value(id).toObject();
            CHECK(read(filename) == bytes && saved["template"].toObject()["version"] == 11);
            const auto data = saved["payload"].toObject();
            if (scenario == "value" || scenario == "partial") {
                CHECK(puts == 0 && uploads == 0 && saved["_conflict"].toBool() && saved["dirty"].toBool());
                CHECK(data == Checklist::correctedDraft(report)["payload"].toObject());
                continue;
            }
            CHECK(puts == (scenario == "closed" ? 2 : 1) && uploads == 1);
            CHECK(remote["status"] == (scenario == "closed" ? "closed" : "draft"));
            CHECK(data["retired_answers"] == archive && saved["dirty"].toBool() == (scenario == "edited"));
            const auto sent = remote["payload"].toObject()["answers"].toObject()["EST.18"].toObject().value("notes");
            CHECK(sent == "Anterior / Original\n" + note);
            if (scenario == "both") {
                CHECK(archive.toObject().contains("MAN.21"));
                CHECK(data["answers"].toObject()["MAN.24"].toObject()["notes"] == "Anterior / Original\nMAN " + note);
            }
            const auto expected = sent.toString() + (scenario == "edited" ? "\nMais / Later" : "");
            CHECK(data["answers"].toObject()["EST.18"].toObject()["notes"] == expected);
            CHECK(saved["photos"].toArray().first().toObject()["uploaded"].toBool());
        }
        return true;
    }

    static bool resolveArchivedConflict(Lem &client, const QJsonObject &remote) {
        const auto local = client.m_current;
        const auto id = local.value("id").toString();
        CHECK(local.value("_conflict").toBool() && local.value("dirty").toBool());
        client.useServerReport();
        CHECK(wait(client) && client.m_current.value("_conflict").toBool());
        client.copyLocalReport();
        CHECK(wait(client));
        client.m_autoSync.stop();
        const auto backup = client.m_current;
        const auto copyId = backup.value("id").toString();
        CHECK(!copyId.isEmpty() && copyId != id && !backup.contains("_conflict"));
        CHECK(backup.value("payload").toObject()["answers"] == local.value("payload").toObject()["answers"]);
        const auto copied = backup.value("photos").toArray();
        const auto source = local.value("photos").toArray();
        CHECK(copied.size() == source.size());
        if (!source.isEmpty()) {
            const auto edited = copied.first().toObject();
            CHECK(edited.value("id") != source.first().toObject().value("id"));
            CHECK(!edited.contains("_replaces_photo_ids"));
            CHECK(read(QUrl(edited.value("path").toString()).toLocalFile()) ==
                  read(QUrl(source.first().toObject().value("path").toString()).toLocalFile()));
        }
        CHECK(!backup.contains("deleted_photos") && !backup.contains("_explicit_photo_removals"));

        // The user can now open the protected original. Their independent draft
        // still has the edited photo, or no photo if removal was intentional.
        client.m_current = client.m_reports.value(id).toObject();
        CHECK(client.m_current.value("deleted_photos") == local.value("deleted_photos"));
        client.useServerReport();
        CHECK(wait(client) && !client.m_current.value("_conflict").toBool());
        CHECK(client.m_current.value("id") == id && !client.m_current.value("dirty").toBool());
        const auto restored = client.m_current.value("photos").toArray();
        CHECK(restored.size() == 1);
        CHECK(restored.first().toObject()["id"] == remote["photos"].toArray().first().toObject()["id"]);
        CHECK(client.m_reports.value(copyId).toObject().value("photos") == backup.value("photos"));
        return true;
    }

    static bool explicitRemovalSync(const QString &root, const QString &key) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        Lem client(root);
        client.demo();
        client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
        client.m_token = "isolated-test-session";
        client.m_autoSync.stop();
        CHECK(QDir().mkpath(client.cacheDir()));
        const QString pid = "00000000-0000-4000-8000-000000000033";
        auto draft = client.m_current;
        const auto id = draft["id"].toString();
        const QJsonArray rows{QJsonObject{{"id", key}, {"kind", "status"}}};
        const QJsonArray groups{QJsonObject{{"id", key.section('.', 0, 0)}, {"items", rows}}};
        draft["template"] = QJsonObject{{"version", 10}, {"sections", groups}};
        const QJsonObject answer{{"value", "OK"}, {"notes", "Ligação Ângela / Field"}};
        draft["payload"] = QJsonObject{{"answers", QJsonObject{{key, answer}}}};
        draft["photos"] = QJsonArray{QJsonObject{{"id", pid}, {"checkpoint", key}, {"mime", "image/png"}}};
        draft["revision"] = 1;
        draft["dirty"] = false;
        auto remote = Checklist::correctedDraft(draft);
        client.m_current = client.receivedPhotoPaths(draft);
        client.m_reports[id] = client.m_current;
        client.removePhoto(pid);
        CHECK(client.releasePhotoSync(id) && client.flushEdits());
        CHECK(client.m_current.value("_explicit_photo_removals").toArray().contains(pid));
        const auto path = "/api/reports/" + id.toUtf8();
        int reads = 0, deletes = 0, unexpected = 0;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
            if (request.startsWith("GET " + path + " ") ||
                request.startsWith("GET " + path + "?include_stored_payload=true ")) {
                ++reads;
                reply(socket, "200 OK", remote);
            } else if (request.startsWith("DELETE " + path + "/photos/" + pid.toUtf8() + "?base_revision=1 ")) {
                ++deletes;
                remote["photos"] = QJsonArray{};
                remote["revision"] = 2;
                remote["stored_payload"] = remote.value("payload");
                reply(socket, "200 OK", {{"id", pid}, {"deleted", true}, {"revision", 2}});
            } else if (request.startsWith("GET /api/work-orders?")) {
                reply(socket, "200 OK", {});
            } else {
                ++unexpected;
                reply(socket, "409 Conflict", {});
            }
        });
        client.m_syncIds = {id};
        client.m_syncing = true;
        client.syncNext(0);
        CHECK(await([&] { return !client.m_syncing; }));
        CHECK(client.flushEdits());
        client.loadUser();
        client.m_current = client.m_reports.value(id).toObject();
        const auto saved = client.m_current;
        CHECK(!saved.isEmpty() && saved["photos"].toArray().isEmpty());
        CHECK(saved["payload"] == draft["payload"] && unexpected == 0);
        if (key == "EST.01") {
            CHECK(deletes == 1 && reads == 2 && !saved["dirty"].toBool());
            CHECK(saved["deleted_photos"].toArray().isEmpty() && !saved.contains("_explicit_photo_removals"));
            return true;
        }
        CHECK(deletes == 0 && reads == 1);
        CHECK(saved["deleted_photos"].toArray().contains(pid));
        CHECK(saved["_explicit_photo_removals"].toArray().contains(pid));
        CHECK(saved["_conflict_reason"].toString().contains("histórico"));
        CHECK(resolveArchivedConflict(client, remote));
        CHECK(reads == 2 && deletes == 0 && unexpected == 0);
        return true;
    }

    static bool archivedPhotoSync(const QString &root, const QString &scenario) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        Lem client(root);
        client.demo();
        client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
        client.m_token = "isolated-test-session";
        client.m_autoSync.stop();
        QImage image(32, 24, QImage::Format_RGB32);
        image.fill(Qt::cyan);
        CHECK(image.save(root + "/pending.png"));
        client.attach("EST.18", QUrl::fromLocalFile(root + "/pending.png"));
        CHECK(await([&] { return !client.attachingFiles(); }));
        CHECK(client.flushEdits());

        // The technician edited an existing image offline, leaving identical
        // answers on both sides. A normal GET only exposes the projected form.
        auto local = client.m_current;
        const auto id = local["id"].toString();
        auto photo = local["photos"].toArray().first().toObject();
        const auto pid = photo["id"].toString();
        const auto bytes = read(QUrl(photo["path"].toString()).toLocalFile());
        const auto digest = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        photo["checkpoint"] = "EST.06";
        photo["_replaces_photo_ids"] = QJsonArray{"previous"};
        local["deleted_photos"] = QJsonArray{"previous"};
        local["photos"] = QJsonArray{photo};
        local["revision"] = 1;
        local["dirty"] = true;
        local.remove("_defer_photo_sync");
        const QJsonArray rows{QJsonObject{{"id", "EST.06"}, {"kind", "status"}}};
        const QJsonArray groups{QJsonObject{{"id", "EST"}, {"items", rows}}};
        local["template"] = QJsonObject{{"version", 10}, {"sections", groups}};
        local["payload"] = QJsonObject{{"answers", QJsonObject{}}};
        local = Checklist::correctedDraft(local);
        client.m_current = local;
        client.m_reports = QJsonObject{{id, local}};
        auto remote = local;
        remote["photos"] = QJsonArray{QJsonObject{{"id", "previous"}, {"checkpoint", "EST.06"},
                                                   {"mime", "image/png"}}};
        remote.remove("deleted_photos");
        const auto path = "/api/reports/" + id.toUtf8();
        const bool full = scenario == "full" || scenario == "v10-lost-full";
        if (scenario == "v10-lost-full") {
            // Recover an older answers PUT first. It did not declare the edit
            // and cannot authorise putting the original into a full backup.
            remote["revision"] = 2;
            local["_inflight_revision"] = 2;
            local["_inflight_payload"] = local.value("payload");
            client.m_current = local;
            client.m_reports[id] = local;
        }
        const bool lost = scenario == "lost" || scenario == "lost-ignored";
        const bool ignored = scenario == "ignored" || scenario == "lost-ignored";
        const auto localFile = QUrl(photo.value("path").toString()).toLocalFile();
        if (scenario == "truncated") CHECK(write(localFile, bytes.chopped(1)));
        int manifests = 0, uploads = 0, unexpected = 0;
        readRequests(server, [&](QTcpSocket *socket, const QByteArray &request) {
            if (request.startsWith("GET " + path + " ")) {
                reply(socket, "200 OK", remote);
            } else if (request.startsWith("GET /api/work-orders?")) {
                reply(socket, "200 OK", {});
            } else if (request.startsWith("PUT " + path + " ")) {
                const auto data = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object();
                if (data["v10_draft_media"].toObject().value(pid) == "EST.06" &&
                    data["v10_draft_media_sizes"].toObject().value(pid).toInteger() == bytes.size())
                    ++manifests;
                if (full) {
                    reply(socket, "409 Conflict", {{"detail", "Limite de 200 evidências no report."}});
                    return;
                }
                remote["revision"] = 2;
                if (!ignored) {
                    auto form = remote.value("template").toObject();
                    form["pending_v10_media"] = QJsonObject{{pid, scenario == "wrong-key" ? "CARG.05" : "EST.06"}};
                    form["pending_v10_media_sizes"] = data["v10_draft_media_sizes"];
                    remote["template"] = form;
                }
                if (lost)
                    reply(socket, "503 Service Unavailable", {});
                else
                    reply(socket, "200 OK", remote);
            } else if (request.startsWith("PUT " + path + "/photos/" + pid.toUtf8() + " ") &&
                       manifests == 1 && request.contains(bytes) && !request.contains("name=\"replaces_id\"")) {
                ++uploads;
                reply(socket, "200 OK", {{"id", pid}, {"digest", digest}});
            } else {
                ++unexpected;
                reply(socket, "409 Conflict", {});
            }
        });
        client.m_syncIds = {id};
        client.m_syncing = true;
        client.syncNext(0);
        CHECK(await([&] { return !client.m_syncing; }));
        if (scenario == "truncated") {
            CHECK(manifests == 0 && uploads == 0 && unexpected == 0);
            CHECK(client.m_current.value("dirty").toBool() && client.m_current.value("revision") == 1);
            CHECK(client.m_current.value("deleted_photos").toArray().contains("previous"));
            CHECK(write(localFile, bytes));
            return true;
        }
        if (lost) {
            CHECK(manifests == 1 && uploads == 0 && client.m_current.value("dirty").toBool());
            client.loadUser();
            client.m_current = client.m_reports.value(id).toObject();
            CHECK(client.m_current.value("_inflight_v10_draft_media").toObject().value(pid) == "EST.06");
            client.m_syncIds = {id};
            client.m_syncing = true;
            client.syncNext(0);
            CHECK(await([&] { return !client.m_syncing; }));
        }
        CHECK(manifests == 1 && unexpected == 0 && read(localFile) == bytes);
        if (ignored || scenario == "wrong-key" || full) {
            CHECK(uploads == 0 && client.m_current.value("revision") == local.value("revision").toInt() +
                  (scenario == "v10-lost-full" ? 1 : 0));
            CHECK(client.m_current.value("dirty").toBool() && client.m_current.value("_conflict").toBool());
            CHECK(client.m_current.value("deleted_photos").toArray().contains("previous"));
            CHECK(client.m_current.value("photos").toArray().size() == 1);
            if (full) {
                CHECK(resolveArchivedConflict(client, remote));
                CHECK(unexpected == 0);
            }
            return true;
        }
        CHECK(uploads == 1 && !client.m_current["dirty"].toBool());
        CHECK(!client.m_current.contains("_inflight_v10_draft_media"));
        CHECK(!client.m_current.value("template").toObject().contains("pending_v10_media"));
        CHECK(!client.m_current.value("template").toObject().contains("pending_v10_media_sizes"));
        CHECK(client.m_current["deleted_photos"].toArray().isEmpty());
        CHECK(client.m_current["photos"].toArray().size() == 2);
        return true;
    }

    static bool historicalMediaSync(const QString &root) {
        for (const QString key : {"EST.06", "CARG.05", "EST.01"})
            CHECK(explicitRemovalSync(root + "/" + key, key));
        for (const QString scenario : {"accepted", "lost", "ignored", "lost-ignored", "wrong-key",
                                       "full", "v10-lost-full", "truncated"})
            CHECK(archivedPhotoSync(root + "/" + scenario, scenario));
        return true;
    }

    static bool migrationSync(const QString &root) {
        // Equal answers do not imply equal forms: a rejected historical closure
        // may need a draft PUT solely to acknowledge the new template/marker.
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        // 0–3 exercise form migration, 4–5 restored scope and ownership,
        // 6 an over-acknowledgement, 7–8 direct and lost closure replies.
        for (int scenario = 0; scenario < 9; ++scenario) {
            Lem client(root + QString::number(scenario)); client.demo();
            CHECK(client.flushEdits());
            QTcpServer server;
            CHECK(server.listen(QHostAddress::LocalHost));
            client.m_server = "http://127.0.0.1:" + QString::number(server.serverPort());
            client.m_token = "isolated-test-session";
            client.m_autoSync.stop(); client.m_manualSync = false;
            CHECK(QDir().mkpath(client.cacheDir()));
            auto local = client.m_current;
            local["revision"] = 1; local["dirty"] = true;
            local.remove("_defer_photo_sync");
            if (scenario == 4 || scenario == 5) {
                local["_order_item"] = "visit";
                local["_conflict"] = true;
                local["_conflict_kind"] = "order_scope";
            }
            if (scenario >= 7) local["status"] = "closed";
            const auto id = local["id"].toString();
            client.m_current = local; client.m_reports = QJsonObject{{id, local}};
            auto remote = local;
            auto schema = remote["template"].toObject();
            if (scenario < 2) schema["version"] = 6;
            if (scenario == 3) schema["version"] = 7;
            if (scenario == 1 || scenario == 3) schema["frozen_upload"] = true;
            remote["template"] = schema;
            if (scenario == 5) remote["owner_id"] = "new-owner";
            if (scenario == 6) remote["payload"] = QJsonObject{{"answers", QJsonObject{{"SEG.01", QJsonObject{{"value","OK"}}}}}};
            if (scenario >= 7) {
                remote["status"] = scenario == 7 ? "draft" : "closed";
                remote["photos"] = QJsonArray{QJsonObject{{"id", "peer-photo"}, {"checkpoint","SITE.02"}, {"mime","image/png"}}};
            }
            int puts = 0;
            QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
                auto socket = server.nextPendingConnection();
                auto buffer = QSharedPointer<QByteArray>::create();
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket, buffer] {
                    *buffer += socket->readAll();
                    const auto end = buffer->indexOf("\r\n\r\n");
                    if (end < 0 || socket->property("sent").toBool()) return;
                    int length = 0;
                    for (const auto &header : buffer->left(end).split('\n'))
                        if (header.toLower().startsWith("content-length:"))
                            length = header.mid(15).trimmed().toInt();
                    if (buffer->size() < end + 4 + length) return;
                    socket->setProperty("sent", true);
                    if (buffer->startsWith("PUT ")) {
                        ++puts;
                        const auto body = QJsonDocument::fromJson(buffer->mid(end + 4, length)).object();
                        remote["template"] = local["template"];
                        remote["payload"] = body["payload"];
                        remote["status"] = body["status"];
                        remote["revision"] = remote["revision"].toInt() + (scenario == 6 ? 2 : 1);
                    }
                    const auto body = QJsonDocument(remote).toJson(QJsonDocument::Compact);
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                                  QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
            });
            client.m_syncing = true;
            client.m_syncIds = {id};
            client.syncNext(0);
            QElapsedTimer timer; timer.start();
            while (client.m_syncing && timer.elapsed() < 5000) QCoreApplication::processEvents();
            client.m_autoSync.stop();
            CHECK(!client.m_syncing);
            if (scenario == 5 || scenario == 6) {
                CHECK(client.m_current["dirty"].toBool() && client.m_current["revision"] == 1);
                CHECK(puts == (scenario == 6 ? 1 : 0));
                continue;
            }
            CHECK(!client.m_current["dirty"].toBool() && !client.m_current["_conflict"].toBool());
            CHECK(puts == (scenario == 2 || scenario == 8 ? 0 : 1));
            if (scenario >= 7) {
                const auto photos = client.m_current["photos"].toArray();
                CHECK(photos.size() == 1 && photos.first().toObject()["id"] == "peer-photo");
                CHECK(photos.first().toObject()["uploaded"].toBool());
            }
            CHECK(remote["template"].toObject()["version"] == local["template"].toObject()["version"]);
            CHECK(!remote["template"].toObject()["frozen_upload"].toBool());
            CHECK(remote["payload"] == local["payload"]);
        }
        return true;
    }
    static bool cleanup(const QString &root) {
        for (const auto &kind : {"conflict", "unconfirmed", "pending-deletion", "confirmed"}) {
            Lem client(root + '/' + kind);
            client.demo();
            QImage image(30, 30, QImage::Format_RGB32);
            image.fill(Qt::cyan);
            const auto path = root + "/cleanup.png";
            CHECK(image.save(path));
            client.attach("EST.01", QUrl::fromLocalFile(path));
            CHECK(client.flushEdits());
            auto report = client.m_current;
            report["status"] = "closed";
            report["dirty"] = false;
            report["revision"] = QString(kind) == "unconfirmed" ? 0 : 3;
            report["last_access"] = 1;
            auto photos = report["photos"].toArray();
            auto photo = photos[0].toObject();
            photo["uploaded"] = true;
            photos[0] = photo;
            report["photos"] = photos;
            if (QString(kind) == "conflict")
                report["_conflict"] = true;
            if (QString(kind) == "pending-deletion")
                report["deleted_photos"] = QJsonArray{"old-evidence"};
            client.m_reports[report["id"].toString()] = report;
            client.m_current = {};
            CHECK(client.persist());
            client.cleanPhotoCache();
            CHECK(QFileInfo::exists(QUrl(photo["path"].toString()).toLocalFile()) ==
                  (QString(kind) != "confirmed"));
        }
        return true;
    }
};

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    app.setApplicationVersion("0.3.0");
    QTemporaryDir root;
    const QString mode = argc > 1 ? argv[1] : "";
#ifdef Q_OS_WIN
    if (mode == "multipart" && !LemReviewTest::lockedSession(root.path() + "/locked"))
        return 1;
#endif
    const bool ok = mode == "storage"     ? LemReviewTest::storage(root.path())
                    : mode == "multipart" ? LemReviewTest::multipartUploads(root.path()) &&
                                             LemReviewTest::sessionExpiry(root.path() + "/expiry") &&
                                             LemReviewTest::manualSyncOnRestore(root.path() + "/pending")
                    : mode == "signature" ? LemReviewTest::signature(root.path())
                    : mode == "rotation" ? LemReviewTest::rotation(root.path())
                    : mode == "rejected-closure" ? (LemReviewTest::rejectedClosure(root.path() + "/validation", 422)
                                                   && LemReviewTest::rejectedClosure(root.path() + "/size", 413)
                                                   && LemReviewTest::pendingSyncStatus(root.path() + "/queue"))
                    : mode == "field-integrity" ? LemReviewTest::fieldIntegrity(root.path())
                    : mode == "revision-restore" ? LemReviewTest::revisionRestore(root.path() + "/restore") &&
                                                  LemReviewTest::cancelledCorrection(root.path() + "/retry")
                    : mode == "migration-sync" ? LemReviewTest::migrationSync(root.path()) &&
                                                 LemReviewTest::historicalMediaSync(root.path() + "/v11") &&
                                                 LemReviewTest::offlineRetirement(root.path())
                    : mode == "evidence-sync" ? LemReviewTest::evidenceSync(root.path()) &&
                                                LemReviewTest::queuedTransferService(root.path() + "/service") &&
                                                LemReviewTest::queuedSyncWhileRefreshing(root.path() + "/queued") &&
                                                LemReviewTest::retryAfterHandover(root.path() + "/handover") &&
                                                LemReviewTest::retryInterruptedQueue(root.path() + "/retry") &&
                                                LemReviewTest::firstUploadOrder(root.path() + "/offline") &&
                                                LemReviewTest::replacementSync(root.path())
                                          : LemReviewTest::cleanup(root.path());
    if (ok)
        qInfo() << "PASS: data safety" << mode;
    return ok ? 0 : 1;
}

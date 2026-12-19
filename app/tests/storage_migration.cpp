// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

#include "AppStorage.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QDebug>
#include <QProcess>
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            qCritical() << "Failed:" << #x;                                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (false)
static void write(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).dir().path());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size())
        qFatal("fixture write failed");
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    CHECK(temp.isValid());
    const auto args = app.arguments();
    if (args.size() == 3 && args[1] == "--second-writer") {
        const auto lock = AppStorage::lockWriter(args[2]);
        if (!lock) return 3;
        write(args[2] + "/other/cache.json", "{}");
        return 0;
    }
    const auto shared = temp.path() + "/profile";
    auto writer = AppStorage::lockWriter(shared);
    CHECK(writer);
    const auto pending = shared + "/tech/edits/report.json";
    const auto notes = QStringLiteral("Revisão Âncora / North").toUtf8();
    write(pending, notes);
    const QStringList second{"--second-writer", shared};
    CHECK(QProcess::execute(app.applicationFilePath(), second) == 3);
    CHECK(!QFile::exists(shared + "/other/cache.json"));
    writer.reset();
    CHECK(QProcess::execute(app.applicationFilePath(), second) == 0);
    QFile savedJournal(pending);
    CHECK(savedJournal.open(QIODevice::ReadOnly) && savedJournal.readAll() == notes);

    const auto old = temp.path() + "/Former Product", target = temp.path() + "/Lem";
    write(old + "/last-user.json", R"({"server":"https://example.test","user":{"id":"tech"}})");
    const auto photo = old + "/scope/tech/photos/evidence.jpg";
    write(photo, "jpeg-fixture");
    write(old + "/scope/tech/edits/report.json",
          QJsonDocument(
              QJsonObject{{"id", "r1"},
                          {"photos", QJsonArray{QJsonObject{
                                         {"path", QUrl::fromLocalFile(photo).toString()}}}}})
              .toJson());
    write(old + "/scope/tech/cache.json",
          QJsonDocument(
              QJsonObject{
                  {"reports",
                   QJsonObject{{"r1", QJsonObject{{"notes", "keep"},
                                                  {"photos", QJsonArray{QJsonObject{
                                                                 {"path", QUrl::fromLocalFile(photo)
                                                                              .toString()}}}}}}}}})
              .toJson());
    // An old lock file in the migration source cannot replace the active lock.
    write(old + "/writer.lock", "legacy lock");
    const auto migrationLock = AppStorage::lockWriter(target);
    CHECK(migrationLock && AppStorage::resolve(target) == target);
    CHECK(QProcess::execute(app.applicationFilePath(), {"--second-writer", target}) == 3);
    CHECK(QFile::exists(old + "/last-user.json"));
    CHECK(QFile::exists(target + "/scope/tech/photos/evidence.jpg"));
    QFile f(target + "/scope/tech/cache.json");
    CHECK(f.open(QIODevice::ReadOnly));
    const auto data = f.readAll();
    f.close();
    CHECK(data.contains("keep"));
    CHECK(data.contains(
        QUrl::fromLocalFile(target + "/scope/tech/photos/evidence.jpg").toString().toUtf8()));
    CHECK(!data.contains(QUrl::fromLocalFile(photo).toString().toUtf8()));
    QFile journal(target + "/scope/tech/edits/report.json");
    CHECK(journal.open(QIODevice::ReadOnly));
    const auto journalData = journal.readAll();
    CHECK(journalData.contains(
        QUrl::fromLocalFile(target + "/scope/tech/photos/evidence.jpg").toString().toUtf8()));
    CHECK(!journalData.contains(QUrl::fromLocalFile(photo).toString().toUtf8()));
    write(old + "/last-user.json", "older-data");
    CHECK(AppStorage::resolve(target) == target);
    QFile current(target + "/last-user.json");
    CHECK(current.open(QIODevice::ReadOnly));
    CHECK(current.readAll().contains("https://example.test"));
    // Ambiguous sibling profiles must never be combined or silently selected.
    const auto other = temp.path() + "/Other Product";
    write(other + "/last-user.json", "{}");
    const auto empty = temp.path() + "/Fresh";
    CHECK(AppStorage::resolve(empty) == empty);
    CHECK(!QFile::exists(empty + "/last-user.json"));
    // Interrupted migrations retry from the source and update stale copied data.
    QTemporaryDir recovery;
    const auto source = recovery.path() + "/Former", dest = recovery.path() + "/Lem";
    write(source + "/last-user.json", "fresh");
    write(source + "/s/u/cache.json", "{}");
    write(dest + "/last-user.json", "stale");
    write(dest + "/.storage-migration.json",
          QJsonDocument(QJsonObject{{"source", source}}).toJson());
    CHECK(AppStorage::resolve(dest) == dest);
    QFile check(dest + "/last-user.json");
    CHECK(check.open(QIODevice::ReadOnly));
    CHECK(check.readAll() == "fresh");
    CHECK(!QFile::exists(dest + "/.storage-migration.json"));
#ifdef Q_OS_WIN
    // A scanner can keep the marker open after the copy succeeds. A second
    // startup must not overwrite edits made while migration was incomplete.
    QTemporaryDir interrupted;
    const auto former = interrupted.path() + "/Former";
    const auto updated = interrupted.path() + "/Lem";
    const auto marker = updated + "/.storage-migration.json";
    const auto reportPath = QStringLiteral("/scope/tech/edits/report.json");
    const auto imagePath = QStringLiteral("/scope/tech/photos/field.png");
    write(former + "/scope/tech/cache.json", "{}");
    write(former + reportPath, R"({"notes":"initial"})");
    write(former + imagePath, "old photo");
    write(marker, QJsonDocument(QJsonObject{{"source", former}}).toJson());
    const auto handle = CreateFileW(QDir::toNativeSeparators(marker).toStdWString().c_str(),
                                    GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(handle != INVALID_HANDLE_VALUE);
    const auto active = AppStorage::resolve(updated);
    CloseHandle(handle);
    CHECK(QFile::exists(marker));
    const auto offline = QJsonDocument(QJsonObject{
        {"notes", QStringLiteral("Ligação Âncora / inspected")},
        {"photos", QJsonArray{QJsonObject{{"path", QUrl::fromLocalFile(active + imagePath).toString()}}}},
    }).toJson();
    write(active + reportPath, offline);
    write(active + imagePath, "offline bytes");
    CHECK(AppStorage::resolve(updated) == updated && !QFile::exists(marker));
    QFile recovered(updated + reportPath);
    CHECK(recovered.open(QIODevice::ReadOnly));
    const auto record = QJsonDocument::fromJson(recovered.readAll()).object();
    CHECK(record["notes"] == QStringLiteral("Ligação Âncora / inspected"));
    CHECK(record["photos"].toArray().first().toObject()["path"] == QUrl::fromLocalFile(updated + imagePath).toString());
    QFile evidence(updated + imagePath);
    CHECK(evidence.open(QIODevice::ReadOnly) && evidence.readAll() == "offline bytes");
#endif
    // Explicit former location is found even when the organization directory changes.
    QTemporaryDir cross;
    const auto legacy = cross.path() + "/LegacyOrg/Former", fresh = cross.path() + "/Lem/Lem";
    write(legacy + "/last-user.json", R"({"server":"https://example.test"})");
    write(legacy + "/s/u/cache.json", "{}");
    CHECK(AppStorage::resolve(fresh, legacy) == fresh);
    CHECK(QFile::exists(fresh + "/last-user.json"));
    CHECK(QFile::exists(legacy + "/last-user.json"));
    write(legacy + "/last-user.json", "older");
    CHECK(AppStorage::resolve(fresh, legacy) == fresh);
    QFile freshFile(fresh + "/last-user.json");
    CHECK(freshFile.open(QIODevice::ReadOnly));
    CHECK(freshFile.readAll().contains("example.test"));
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    // Exercise the real organization/application rename using isolated XDG locations.
    QTemporaryDir profile;
    qputenv("XDG_DATA_HOME", (profile.path() + "/data").toUtf8());
    qputenv("XDG_CONFIG_HOME", (profile.path() + "/config").toUtf8());
    QCoreApplication::setOrganizationName("LEM");
    QCoreApplication::setApplicationName("LEM");
    const auto formerRoot = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    write(formerRoot + "/last-user.json",
          R"({"server":"https://custom.example.test","user":{"id":"tech"}})");
    write(formerRoot + "/s/tech/cache.json", "{}");
    {
        QSettings previous;
        previous.setValue("server", "https://custom.example.test");
        previous.sync();
    }
    QCoreApplication::setOrganizationName("Lem");
    QCoreApplication::setApplicationName("Lem");
    const auto expected = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    CHECK(AppStorage::prepare() == expected);
    CHECK(QCoreApplication::organizationName() == "Lem" &&
          QCoreApplication::applicationName() == "Lem");
    CHECK(QFile::exists(expected + "/last-user.json"));
    CHECK(QFile::exists(formerRoot + "/last-user.json"));
    CHECK(QSettings().value("server").toString() == "https://custom.example.test");
#endif
    // Explicit profiles isolate the controller's settings and the QML legal notices.
    QTemporaryDir desktop;
    const auto normal = desktop.filePath("Lem");
    const auto chosen = desktop.filePath(QStringLiteral("Revisão Âncora - Field"));
    QString error;
    auto selectDirectory = [&](const QStringList &options) {
        error.clear();
        return AppStorage::customDirectory(QStringList{"Lem"} + options, normal, error);
    };
    CHECK(selectDirectory({}).isEmpty() && error.isEmpty());
    CHECK(selectDirectory({"--data-dir", normal}).isEmpty() && error.isEmpty());
    const auto selected = selectDirectory({"--data-dir", chosen});
    CHECK(!selected.isEmpty() && selected == QFileInfo(chosen).canonicalFilePath());
    CHECK(selectDirectory({"--data-dir=" + chosen + "/."}) == QFileInfo(chosen).canonicalFilePath());
#ifdef Q_OS_WIN
    // A junction can be created by an ordinary user and must restore the same window.
    const auto alias = desktop.filePath("Alias");
    QProcess junction;
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LEM_TEST_ALIAS", alias);
    env.insert("LEM_TEST_TARGET", chosen);
    junction.setProcessEnvironment(env);
    junction.start("powershell.exe", {"-NoProfile", "-NonInteractive", "-Command",
        "New-Item -ItemType Junction -Path $env:LEM_TEST_ALIAS -Target $env:LEM_TEST_TARGET -ErrorAction Stop"});
    CHECK(junction.waitForFinished() && junction.exitCode() == 0);
    CHECK(selectDirectory({"--data-dir", alias}) == selected);
#endif
    CHECK(selectDirectory({"--data-dir"}).isEmpty() && !error.isEmpty());
    CHECK(selectDirectory({"--data-dir="}).isEmpty() && !error.isEmpty());
    CHECK(selectDirectory({"--data-dir", "--demo"}).isEmpty() && !error.isEmpty());
    CHECK(selectDirectory({"--data-dir", chosen, "--data-dir", normal}).isEmpty() && !error.isEmpty());
    CHECK(selectDirectory({"--smoke-test", "--data-dir", chosen}).isEmpty() && !error.isEmpty());
    const auto regularFile = desktop.filePath("file.txt");
    write(regularFile, "preserve");
    CHECK(selectDirectory({"--data-dir", regularFile}).isEmpty() && !error.isEmpty());

    QCoreApplication::setOrganizationName("Lem");
    QCoreApplication::setApplicationName("Lem");
    CHECK(AppStorage::configureProfileSettings(chosen));
    const QString setting = QStringLiteral("Ligação São João / Field");
    {
        QSettings settings;
        CHECK(settings.fileName().startsWith(chosen + '/'));
        settings.setValue("LegalDocumentNotices/seen", setting);
        settings.sync();
        CHECK(settings.status() == QSettings::NoError);
    }
    write(chosen + "/last-user.json", "{}");
    CHECK(AppStorage::resolve(normal) == normal && !AppStorage::hasData(normal));
    const auto separate = desktop.filePath("Second");
    CHECK(AppStorage::configureProfileSettings(separate));
    CHECK(!QSettings().contains("LegalDocumentNotices/seen"));
    CHECK(AppStorage::configureProfileSettings(chosen));
    CHECK(QSettings().value("LegalDocumentNotices/seen").toString() == setting);
    qInfo() << "Storage migration passed";
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

// Startup-only storage migration helpers. Copy old data rather than moving it.
// The migration marker supports retrying an interrupted copy; original data remains
// available as a fallback. Rewrite private file URLs in BOTH cache and edit journals.
// See docs/build-and-release.md before changing compatibility keys.

#pragma once
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrl>
#include <QSet>
#include <QCoreApplication>
#include <QSaveFile>
#include <QLockFile>
#include <memory>
#include <QSettings>
#include <QStandardPaths>
#ifdef Q_OS_WIN
#include <QScopeGuard>
#include <QtCore/qt_windows.h>
#endif

namespace AppStorage {
// An explicit desktop profile uses its own settings for both C++ and QML.
inline const QString profileSettingsDirectory = QStringLiteral(".lem-settings");

inline QString canonicalDirectory(const QString &path) {
#ifdef Q_OS_WIN
    // Qt's canonicalFilePath can retain a directory junction. Ask the filesystem
    // for the opened directory's final path so both spellings activate one window.
    const auto native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()).toStdWString();
    const auto handle = CreateFileW(native.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return {};
    const auto closeHandle = qScopeGuard([handle] { CloseHandle(handle); });
    const DWORD size = GetFinalPathNameByHandleW(handle, nullptr, 0, FILE_NAME_NORMALIZED);
    if (!size)
        return {};
    std::wstring buffer(size, L'\0');
    const DWORD length = GetFinalPathNameByHandleW(handle, buffer.data(), size, FILE_NAME_NORMALIZED);
    if (!length || length >= size)
        return {};
    auto finalPath = QDir::fromNativeSeparators(QString::fromWCharArray(buffer.data(), length));
    if (finalPath.startsWith("//?/UNC/", Qt::CaseInsensitive))
        return "//" + finalPath.mid(8);
    if (finalPath.startsWith("//?/"))
        return finalPath.mid(4);
    return finalPath;
#else
    return QFileInfo(path).canonicalFilePath();
#endif
}

// An empty result selects the usual profile unless error describes a rejected option.
inline QString customDirectory(const QStringList &arguments, const QString &defaultDirectory,
                               QString &error) {
    const QString option = QStringLiteral("--data-dir");
    QString requested;
    for (qsizetype i = 1; i < arguments.size(); ++i) {
        const auto &arg = arguments.at(i);
        if (arg == "--")
            break;
        if (arg != option && !arg.startsWith(option + '='))
            continue;
        if (!requested.isEmpty()) {
            error = QStringLiteral("Indique --data-dir apenas uma vez.");
            return {};
        }
        if (arg == option) {
            if (i + 1 < arguments.size() && !arguments.at(i + 1).startsWith('-'))
                requested = arguments.at(++i);
        } else {
            requested = arg.mid(option.size() + 1);
        }
        if (requested.trimmed().isEmpty()) {
            error = QStringLiteral("Indique uma pasta após --data-dir.");
            return {};
        }
    }
    if (requested.isEmpty())
        return {};
    if (arguments.contains("--smoke-test") || arguments.contains("--screenshot")) {
        error = QStringLiteral("--smoke-test e --screenshot já utilizam uma pasta temporária.");
        return {};
    }
    if (!QDir().mkpath(requested)) {
        error = QStringLiteral("Não foi possível abrir ou criar a pasta de dados: %1").arg(requested);
        return {};
    }
    const auto canonical = canonicalDirectory(requested);
    if (canonical.isEmpty()) {
        error = QStringLiteral("Não foi possível identificar a pasta de dados: %1").arg(requested);
        return {};
    }
    // The usual path and its aliases must still share the legacy settings and writer.
    const auto normal = canonicalDirectory(defaultDirectory);
    return !normal.isEmpty() && QFileInfo(canonical) == QFileInfo(normal) ? QString{} : canonical;
}

inline bool configureProfileSettings(const QString &root) {
    const auto settings = root + '/' + profileSettingsDirectory;
    if (!QDir().mkpath(settings))
        return false;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings);
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, settings + "/system");
    return true;
}

// Legacy migration copies into the default profile, so its lock must stay outside.
// Explicit profiles skip migration and only need write access inside their directory.
inline std::unique_ptr<QLockFile> lockWriter(const QString &profile, bool custom = false) {
    const auto path = custom ? profile + "/.lem-writer.lock" : profile + ".writer.lock";
    auto lock = std::make_unique<QLockFile>(path);
    lock->setStaleLockTime(0);
    if (!QDir().mkpath(profile) || !lock->tryLock(0)) return {};
    return lock;
}

inline bool hasData(const QString &root) {
    if (root.isEmpty())
        return false;
    if (QFile::exists(root + "/last-user.json"))
        return true;
    QDir dir(root);
    for (const auto &scope : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        for (const auto &user :
             QDir(root + '/' + scope).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (QFile::exists(root + '/' + scope + '/' + user + "/cache.json"))
                return true;
    return false;
}
inline bool copyTree(const QString &source, const QString &target) {
    if (!QDir().mkpath(target))
        return false;
    for (const auto &entry : QDir(source).entryInfoList(QDir::Files | QDir::Dirs |
                                                        QDir::NoDotAndDotDot | QDir::Hidden)) {
        if (entry.isSymLink())
            continue;
        const auto destination = target + '/' + entry.fileName();
        if (entry.isDir()) {
            if (!copyTree(entry.absoluteFilePath(), destination))
                return false;
        } else {
            QFile input(entry.absoluteFilePath());
            QSaveFile output(destination);
            if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
                return false;
            while (!input.atEnd()) {
                const auto chunk = input.read(1024 * 1024);
                if (chunk.isEmpty() && input.error() != QFile::NoError)
                    return false;
                if (output.write(chunk) != chunk.size())
                    return false;
            }
            if (!output.commit())
                return false;
        }
    }
    return true;
}
inline QJsonValue relocateValue(const QJsonValue &value, const QString &source,
                                const QString &destination) {
    if (value.isObject()) {
        auto object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it)
            it.value() = relocateValue(it.value(), source, destination);
        return object;
    }
    if (value.isArray()) {
        auto array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            array[i] = relocateValue(array[i], source, destination);
        return array;
    }
    if (value.isString()) {
        const QUrl url(value.toString());
        if (url.isLocalFile() && url.toLocalFile().startsWith(source + '/'))
            return QUrl::fromLocalFile(destination + url.toLocalFile().mid(source.size()))
                .toString();
    }
    return value;
}
inline bool relocateCaches(const QString &root, const QString &source, const QString &destination) {
    for (const auto &entry :
         QDir(root).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (entry.isSymLink())
            continue;
        if (entry.isDir()) {
            if (!relocateCaches(entry.absoluteFilePath(), source, destination))
                return false;
        } else if (entry.fileName() == "cache.json" ||
                   (QFileInfo(root).fileName() == "edits" && entry.suffix() == "json")) {
            QFile input(entry.absoluteFilePath());
            if (!input.open(QIODevice::ReadOnly))
                return false;
            QJsonParseError error;
            const auto doc = QJsonDocument::fromJson(input.readAll(), &error);
            input.close();
            if (error.error != QJsonParseError::NoError || !doc.isObject())
                return false;
            QSaveFile output(entry.absoluteFilePath());
            if (!output.open(QIODevice::WriteOnly))
                return false;
            const auto bytes =
                QJsonDocument(relocateValue(doc.object(), source, destination).toObject()).toJson();
            if (output.write(bytes) != bytes.size() || !output.commit())
                return false;
        }
    }
    return true;
}
// Discover older sibling storage by its data format, not an old product name.
// Keep the original files; a failed copy uses the original directory this session.
inline QString resolve(const QString &destination, const QString &legacySource = {}) {
    const auto marker = destination + "/.storage-migration.json";
    QString source;
    QFile pending(marker);
    if (pending.open(QIODevice::ReadOnly))
        source = QJsonDocument::fromJson(pending.readAll()).object()["source"].toString();
    pending.close();
    if (source.isEmpty()) {
        if (hasData(destination))
            return destination;
        const auto parent = QFileInfo(destination).dir();
        QStringList candidates;
        for (const auto &entry : parent.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (!entry.isSymLink() &&
                !QFileInfo(entry.filePath() + '/' + profileSettingsDirectory).isDir() &&
                entry.absoluteFilePath() != QFileInfo(destination).absoluteFilePath() &&
                hasData(entry.absoluteFilePath()))
                candidates << entry.absoluteFilePath();
        if (hasData(legacySource) &&
            QFileInfo(legacySource).absoluteFilePath() != QFileInfo(destination).absoluteFilePath())
            source = legacySource;
        else {
            if (candidates.size() != 1)
                return destination;
            source = candidates.first();
        }
        if (!QDir().mkpath(destination))
            return source;
        QSaveFile record(marker);
        if (!record.open(QIODevice::WriteOnly))
            return source;
        const auto bytes = QJsonDocument(QJsonObject{{"source", source}}).toJson();
        if (record.write(bytes) != bytes.size() || !record.commit())
            return source;
    }
    if (!hasData(source))
        return destination;
    if (!copyTree(source, destination) || !relocateCaches(destination, source, destination))
        return source;
    // A surviving marker makes the next startup copy the old profile again.
    // Keep edits at the source until the destination can be made authoritative.
    if (!QFile::remove(marker))
        return source;
    return destination;
}
inline QString prepare() {
    const auto destination = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    // Compatibility keys: retain the former identity only for locating existing data.
    const auto organization = QCoreApplication::organizationName();
    const auto application = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName("LEM");
    QCoreApplication::setApplicationName("LEM");
    const auto legacyRoot = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QCoreApplication::setOrganizationName(organization);
    QCoreApplication::setApplicationName(application);
    auto root = resolve(destination, legacyRoot);
    QSettings settings;
    if (!settings.contains("server")) {
        QFile session(root + "/last-user.json");
        if (session.open(QIODevice::ReadOnly)) {
            const auto server =
                QJsonDocument::fromJson(session.readAll()).object()["server"].toString();
            if (!server.isEmpty())
                settings.setValue("server", server);
        }
    }
    if (!settings.contains("server")) {
        QSettings legacySettings(QSettings::NativeFormat, QSettings::UserScope, "LEM", "LEM");
        const auto server = legacySettings.value("server").toString();
        if (!server.isEmpty())
            settings.setValue("server", server);
    }
    if (!settings.contains("server")) {
        QSet<QString> servers;
        const auto organization = QCoreApplication::organizationName();
        const auto application = QCoreApplication::applicationName();
        QSettings groupSettings(QSettings::NativeFormat, QSettings::UserScope, organization,
                                QString());
        for (const auto &group : groupSettings.childGroups()) {
            if (group == application)
                continue;
            groupSettings.beginGroup(group);
            const auto value = groupSettings.value("server").toString();
            groupSettings.endGroup();
            if (!value.isEmpty())
                servers.insert(value);
        }
        for (const auto &base :
             QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation)) {
            QDir directory(base + '/' + organization);
            for (const auto &file : directory.entryInfoList({"*.conf", "*.ini"}, QDir::Files)) {
                if (file.completeBaseName() == application)
                    continue;
                QSettings oldSettings(file.absoluteFilePath(), QSettings::IniFormat);
                const auto value = oldSettings.value("server").toString();
                if (!value.isEmpty())
                    servers.insert(value);
            }
        }
        if (servers.size() == 1)
            settings.setValue("server", *servers.constBegin());
    }
    return root;
}
} // namespace AppStorage

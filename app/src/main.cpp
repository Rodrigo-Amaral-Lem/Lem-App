// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

// Process entry point: configure TLS/style/identity, resolve storage, then expose Lem to QML.
// Smoke/screenshot flags use controlled startup paths for automated validation.

#include <QGuiApplication>
#ifdef Q_OS_ANDROID
#include <QDesktopServices>
#endif
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTimer>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QSslSocket>
#include <QDebug>
#include <QIcon>
#ifdef LEM_WINDOWS_STANDALONE
#include <QImageReader>
#endif
#include "Lem.h"
#include "Theme.h"
#include "ReleaseUpdates.h"
#include "AppStorage.h"
#ifdef Q_OS_WIN
#include "WindowsBackground.h"
#include <optional>
#endif
#ifdef Q_OS_ANDROID
#include "AndroidBackground.h"
#endif
int main(int argc, char **argv) {
#ifdef Q_OS_ANDROID
    // Must run before any Qt Network use. These names match the packaged libraries.
    qputenv("ANDROID_OPENSSL_SUFFIX", "_3");
#endif
    QQuickStyle::setStyle("Fusion");
#ifdef Q_OS_WIN
    QApplication app(argc, argv);
#else
    QGuiApplication app(argc, argv);
#endif
    app.setOrganizationName("Lem");
    app.setApplicationName("Lem");
    app.setApplicationDisplayName("Lem");
    app.setApplicationVersion(LEM_VERSION_NAME);
#ifdef Q_OS_ANDROID
    // Keep evidence if a platform window closure ends the process again.
    QObject::connect(&app, &QGuiApplication::lastWindowClosed, &app, []() {
        qInfo() << "Lem lifecycle: lastWindowClosed";
    });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, []() {
        qInfo() << "Lem lifecycle: aboutToQuit, windows=" << QGuiApplication::allWindows().size();
    });
#endif
    applyLightTheme();
    app.setWindowIcon(QIcon(":/branding/lem-icon-256.png"));
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    app.setDesktopFileName("lem");
#endif
#ifdef Q_OS_ANDROID
    qInfo().noquote() << "Lem TLS: suffix=" << qgetenv("ANDROID_OPENSSL_SUFFIX")
                      << "backends=" << QSslSocket::availableBackends().join(',')
                      << "active=" << QSslSocket::activeBackend()
                      << "supportsSsl=" << QSslSocket::supportsSsl()
                      << "build=" << QSslSocket::sslLibraryBuildVersionString()
                      << "runtime=" << QSslSocket::sslLibraryVersionString();
#endif
    bool smoke = app.arguments().contains("--smoke-test");
#ifdef LEM_WINDOWS_STANDALONE
    // The isolated release smoke test covers TLS, evidence photos and the SVG logo.
    if (smoke) {
        const auto imageFormats = QImageReader::supportedImageFormats();
        if (!QSslSocket::availableBackends().contains("schannel") || !QSslSocket::supportsSsl()
            || !imageFormats.contains("jpeg") || !imageFormats.contains("svg")) {
            qCritical() << "Standalone build is missing Schannel TLS, JPEG or SVG support.";
            return 5;
        }
    }
#endif
    QTemporaryDir temp;
    // Screenshot/demo validation must never read or overwrite the user's drafts.
    const bool screenshot = app.arguments().contains("--screenshot");
    QString customDirectory;
#ifndef Q_OS_ANDROID
    const auto defaultDirectory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QString directoryError;
    customDirectory = AppStorage::customDirectory(app.arguments(), defaultDirectory, directoryError);
    if (!directoryError.isEmpty()) {
        qCritical().noquote() << directoryError;
        return 2;
    }
#endif
#ifdef Q_OS_WIN
    std::optional<WindowsInstance> instance;
    if (!smoke && !screenshot) {
        instance.emplace(WindowsInstance::eventName(customDirectory).c_str());
        if (!instance->event) {
            qCritical() << "Não foi possível verificar a instância de Lem em execução.";
            return 1;
        }
        if (instance->existing) return 0;
    }
#endif
#ifndef Q_OS_ANDROID
    // Own the profile before storage discovery or migration can write a journal.
    const auto profile = customDirectory.isEmpty() ? defaultDirectory : customDirectory;
    std::unique_ptr<QLockFile> profileLock;
    if (!smoke && !screenshot) {
        profileLock = AppStorage::lockWriter(profile, !customDirectory.isEmpty());
        if (!profileLock) {
            qWarning().noquote() << "Não foi possível bloquear a pasta de dados:" << profile;
            return 1;
        }
        if (!customDirectory.isEmpty() && !AppStorage::configureProfileSettings(customDirectory)) {
            qCritical().noquote() << "Não foi possível criar a pasta de definições:" << profile;
            return 1;
        }
    }
#endif
    QString storage = customDirectory;
    if (smoke || screenshot)
        storage = temp.path();
    else if (storage.isEmpty())
        storage = AppStorage::prepare();
    Lem lem(storage);
#ifdef Q_OS_ANDROID
    if (lem.entraAuth())
        QDesktopServices::setUrlHandler("com.loadingelectricmobility.lem", &lem, "microsoftReturnReceived");
#endif
#ifdef LEM_RELEASE_PLATFORM
    const QString platform = QStringLiteral(LEM_RELEASE_PLATFORM);
#else
    const QString platform;
#endif
    ReleaseUpdates releases(storage + "/release-updates.ini", platform, QStringLiteral(LEM_RELEASE_AUTH),
                            QUrl("https://api.github.com/repos/Rodrigo-Amaral-Lem/Lem-App/releases"));
    const auto applyPolicy = [&] { releases.setPolicy(lem.clientCompatibility(), lem.server()); };
    QObject::connect(&lem, &Lem::compatibilityChanged, &releases, applyPolicy);
    applyPolicy();
    QTimer releaseTimer;
    if (!smoke && !screenshot) {
        QObject::connect(&releaseTimer, &QTimer::timeout, &releases, &ReleaseUpdates::refresh);
        releaseTimer.start(6 * 60 * 60 * 1000);
        QTimer::singleShot(0, &lem, &Lem::checkStartupClientPolicy);
        QTimer::singleShot(0, &releases, &ReleaseUpdates::refresh);
    }
    if (smoke || app.arguments().contains("--demo"))
        lem.demo();
    QQmlApplicationEngine engine;
#ifdef LEM_WINDOWS_STANDALONE
    // Do not silently fall back to the developer's installed QML tree.
    engine.setImportPathList({QStringLiteral("qrc:/qt/qml"),
                              QStringLiteral("qrc:/qt-project.org/imports")});
#endif
    if (smoke || app.arguments().contains("--screenshot"))
        engine.setInitialProperties({{"splashActive", false}});
    engine.rootContext()->setContextProperty("releaseUpdates", &releases);
    engine.rootContext()->setContextProperty("lem", &lem);
    engine.rootContext()->setContextProperty("qtRuntimeVersion", QString::fromLatin1(qVersion()));
    bool warnings = false;
    QObject::connect(&engine, &QQmlEngine::warnings, &app,
                     [&](const QList<QQmlError> &) { warnings = true; });
    engine.loadFromModule("Lem", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
#ifdef Q_OS_WIN
    std::optional<WindowsBackground> background;
    if (instance)
        background.emplace(qobject_cast<QWindow *>(engine.rootObjects().first()), lem, instance->event);
#elif defined(Q_OS_ANDROID)
    AndroidBackground background(lem);
#endif
    if (engine.rootObjects().first()->property("interfaceRevision").toString() != "bounds032-safearea1") {
        qCritical() << "Interface QML desatualizada: reconfigure e compile num diretório de build novo.";
        return 4;
    }
    if (app.arguments().contains("--screenshot") && app.arguments().contains("--preview-page"))
        engine.rootObjects().first()->setProperty(
            "page", app.arguments().value(app.arguments().indexOf("--preview-page") + 1));
    if (app.arguments().contains("--mobile-preview")) {
        auto w = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        w->setWidth(390);
        w->setHeight(844);
    }
    if (app.arguments().contains("--screenshot"))
        QTimer::singleShot(750, &app, [&]() {
            auto w = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            bool ok = w->grabWindow().save(
                app.arguments().value(app.arguments().indexOf("--screenshot") + 1));
            app.exit(ok ? 0 : 3);
        });
    if (smoke)
        QTimer::singleShot(500, &app,
                           [&]() { app.exit(warnings || lem.sections().size() != 7 ? 2 : 0); });
    return app.exec();
}

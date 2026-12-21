# SPDX-License-Identifier: GPL-3.0-only
# Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

"""Update and blocked-login notices survive transient status messages."""

from pathlib import Path
from PySide6.QtGui import QDesktopServices

source = Path(__file__).with_name("test_report_tabs.py")
prefix, _, _ = source.read_text().partition("def run_tests():")
exec(compile(prefix, str(source), "exec"))


class DownloadHandler(QObject):
    def __init__(self):
        super().__init__()
        self.urls = []

    @Slot(QUrl)
    def capture(self, url):
        self.urls.append(url.toString())


class DemoUpdates(QObject):
    changed = Signal()
    supported = Property(bool, lambda self: True, constant=True)
    checking = Property(bool, lambda self: False, constant=True)
    notice = Property("QVariantMap", lambda self: self.value, notify=changed)
    includePre = Property(bool, lambda self: False, constant=True)
    weekly = Property(bool, lambda self: True, constant=True)

    def __init__(self):
        super().__init__()
        self.value = {}

    @Slot(result=bool)
    def due(self):
        return bool(self.value)

    @Slot()
    def shown(self):
        pass


def checks():
    try:
        w.setWidth(390)
        w.setHeight(844)
        handler = DownloadHandler()
        QDesktopServices.setUrlHandler("lem-test-download", handler, "capture")
        releases = DemoUpdates()
        w.setProperty("updater", releases)
        w.setProperty("splashActive", False)
        w.requestActivate()
        for allowed in [True, False]:
            values["clientCompatibility"] = {
                "checked": True,
                "compatible": allowed,
                "update_available": allowed,
                "minimum_version": "0.1.28",
                "latest_version": "0.1.33",
                "message": (
                    "Atualize quando possível."
                    if allowed
                    else "Versão incompatível. Instale 0.1.33."
                ),
                "update_url": "https://lem.example.org/download",
            }
            releases.value = {"required": not allowed, "version": "0.1.33",
                              "notes": "Correção · English", "url": "lem-test-download://release/LEM-0.1.33-windows-x86_64-legacy.exe",
                              "warning": "" if allowed else "É necessário atualizar para aceder ao servidor."}
            releases.changed.emit()
            lem.changed.emit()
            lem.compatibilityChanged.emit()
            QTest.qWait(120)
            assert js("versionDialog.opened")
            assert js("versionDialog.title") == (
                "Atualização disponível" if allowed else "Atualização necessária"
            )
            assert js("win.releaseNotice.version") == "0.1.33"
            assert js("win.releaseNotice.notes") == "Correção · English"
            assert not handler.urls
            download = w.findChild(QObject, "versionDownloadButton")
            download.clicked.emit()
            assert handler.urls == [releases.value["url"]]
            handler.urls.clear()
            values["message"] = "Catálogo atualizado."
            lem.changed.emit()
            assert js("versionDialog.opened")
            js("versionDialog.close();loginDialog.open()")
            QTest.qWait(150)
            assert js("accountVersionStatus.visible")
            assert js("accountVersionStatus.text") == values["clientCompatibility"]["message"]

            # Editing the destination does not apply it until sign-in. Neither the
            # version label nor a repeated status may describe the previous target.
            previous = values["server"]
            values["message"] = values["clientCompatibility"]["message"]
            lem.changed.emit()
            js('serverField.text = "https://qa.example.test:4443/"')
            assert js("accountVersionStatus.text") == (
                "A compatibilidade será verificada ao entrar no servidor indicado."
            )
            assert not js("accountMessage.visible")
            assert values["server"] == previous
            values["message"] = "Ligação indisponível · Âncora / Field"
            lem.changed.emit()
            assert js("accountMessage.visible")
            assert js("accountMessage.text") == values["message"]
            js('serverField.text = "  " + lem.server + "/// "')
            assert js("accountVersionStatus.text") == values["clientCompatibility"]["message"]
            js("serverField.text = lem.server")
            js("loginDialog.close()")
            QTest.qWait(100)
        values["clientCompatibility"] = {}
        values["sessionPending"] = True
        values["user"] = {"id": "offline-account"}
        lem.changed.emit()
        lem.compatibilityChanged.emit()
        js("loginDialog.open()")
        for width, height in ((540, 1080), (320, 640), (1080, 540)):
            w.setWidth(width)
            w.setHeight(height)
            QTest.qWait(150)
            assert "por validar" in js("accountSessionStatus.text")
            assert js("accountOfflineNote.visible")
            assert js("loginScroll.contentWidth === loginScroll.width")
            assert js("serverField.x + serverField.width <= loginScroll.width"), js(
                "JSON.stringify({window:win.width,dialog:loginDialog.width,viewport:loginScroll.width,"
                "form:loginForm.width,formImplicit:loginForm.implicitWidth,scrollbar:loginScrollbar.width,"
                "fieldX:serverField.x,fieldWidth:serverField.width,fieldImplicit:serverField.implicitWidth})"
            )
            assert js("accountOfflineNote.contentWidth <= accountOfflineNote.width + 1")
            assert js("loginScroll.contentHeight >= loginForm.height")
        js("loginDialog.close()")
        QDesktopServices.unsetUrlHandler("lem-test-download")
        assert not errors, errors
        print("PASS: version notices and pending-session layout in portrait, landscape and narrow widths")
        app.exit(0)
    except Exception:
        import traceback

        traceback.print_exc()
        app.exit(1)


QTimer.singleShot(2400, checks)
rc = app.exec()
del engine
sys.exit(rc)

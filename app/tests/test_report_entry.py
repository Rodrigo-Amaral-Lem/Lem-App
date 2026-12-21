# SPDX-License-Identifier: GPL-3.0-only
"""Photo-assisted readings and deliberate activation of report observations."""
from pathlib import Path
from PySide6.QtGui import QWheelEvent
from shiboken6 import delete

source = Path(__file__).with_name("test_report_tabs.py")
exec(compile(source.read_text().partition("def run_tests():")[0], str(source), "exec"))


def reveal(key):
    js(f'jumpTo(4, "{key}")')
    QTest.qWait(120)


def visual(name):
    item = find_visual(w.contentItem(), name)
    assert item is not None, name
    return item


def check_reading_zoom(field):
    photo = visual("measurementPhoto")
    for _ in range(80):
        if photo.property("paintedWidth") > 0:
            break
        QTest.qWait(25)
    assert photo.property("paintedWidth") > 0 and photo.parentItem().clip()
    centre = photo.mapToScene(QPoint(round(photo.width() / 2), round(photo.height() / 2))).toPoint()
    detail = centre + QPoint(34, 0)
    pixel = photo.mapFromScene(detail)
    device = QTest.createTouchDevice()

    def pinch(action, radius):
        event = QTest.touchEvent(w, device)
        for finger, offset in enumerate((-radius, radius)):
            getattr(event, action)(finger, detail + QPoint(offset, 0), w)
        event.commit()
        QTest.qWait(25)

    pinch("press", 12)
    pinch("move", 28)
    pinch("move", 80)
    pinch("release", 80)
    enlarged = photo.scale()
    assert enlarged > 2 and photo.rotation() == 0, enlarged
    anchored = photo.mapToScene(pixel).toPoint()
    assert (anchored - detail).manhattanLength() <= 2, (anchored, detail, photo.position(), enlarged)
    before = photo.position()
    QTest.touchEvent(w, device).press(0, centre, w).commit()
    for offset in (QPoint(24, 18), QPoint(80, 60)):
        QTest.touchEvent(w, device).move(0, centre + offset, w).commit()
        QTest.qWait(25)
    QTest.touchEvent(w, device).release(0, centre + offset, w).commit()
    QTest.qWait(25)
    assert photo.x() > before.x() and photo.y() > before.y(), (before, photo.position())
    assert field.hasActiveFocus() and field.property("text") == "398.2"
    QTest.keyClick(w, Qt.Key_Backspace)
    assert field.property("text") == "398." and photo.scale() == enlarged

    # A keyboard resize or rotation can make a pan axis temporarily unavailable.
    # Keep the same point of the enlarged photograph when returning to portrait.
    panned = photo.position()
    w.resize(740, 330)
    QTest.qWait(120)
    assert abs(photo.x()) <= photo.property("limitX") + 0.1
    assert abs(photo.y()) <= photo.property("limitY") + 0.1
    w.resize(360, 800)
    QTest.qWait(120)
    assert (photo.position() - panned).manhattanLength() < 1, (panned, photo.position())
    assert field.hasActiveFocus() and field.property("text") == "398."

    pinch("press", 90)
    pinch("move", 60)
    pinch("move", 5)
    pinch("release", 5)
    assert photo.scale() == 1 and photo.x() == photo.y() == 0

    js("androidCamera=false")
    wheel = QWheelEvent(detail, w.mapToGlobal(detail), QPoint(), QPoint(0, 120 * 20),
                        Qt.NoButton, Qt.NoModifier, Qt.ScrollPhase.NoScrollPhase, False)
    app.sendEvent(w, wheel)
    QTest.qWait(25)
    assert photo.scale() == 8 and field.hasActiveFocus()
    js("androidCamera=true")


try:
    w.setWidth(360)
    w.setHeight(800)
    js('splashActive=false; androidCamera=true; page="report"; selectSection(4)')
    QTest.qWait(100)
    report = values["current"]
    answers = report["payload"]["answers"]
    for number in range(1, 25):
        key = f"MAN.{number:02d}"
        expected = 4 <= number <= 10 or number in (13, 14) or 16 <= number <= 20
        assert js(f'Measurements.photoEntry("{key}")') == expected, key

    # The editor and warning show today's code, but saved answers and photos
    # continue using the permanent key even if a number is reused.
    section = next(group for group in values["sections"] if group["id"] == "MAN")
    for item in section["items"]:
        if item["id"] == "MAN.04":
            item["display_code"] = "LEI.41"
        elif item["id"] == "MAN.20":
            item["display_code"] = "MAN.04"
    lem.changed.emit()
    QTest.qWait(80)
    assert js('copiedCodes("MAN").startsWith("LEI.41, ")')
    assert js('copiedCodes("MAN").endsWith(", MAN.04")')

    image = QUrl.fromLocalFile(str(PROJECT_ROOT / "app/assets/lem-icon-256.png")).toString()
    report["photos"] = [
        {"id": "first", "checkpoint": "MAN.04", "mime": "image/png", "path": image, "uploaded": True},
        {"id": "second", "checkpoint": "MAN.04", "mime": "image/png", "path": "", "uploaded": True},
    ]
    custom = "Ângela · ligação à terra / Earth"
    lem.answer("MAN.04", "401 V", custom)
    reveal("MAN.04")
    pointer_click("value_MAN.04")
    assert js('measurementDialog.visible && measurementDialog.photo.id === "first"')
    assert js('measurementDialog.displayCode === "LEI.41"')
    assert js('measurementDialog.checkpoint === "MAN.04"')
    field = visual("measurementReading")
    assert field.property("text") == "401"
    field.setProperty("text", "398.2")
    check_reading_zoom(field)
    pointer_click("cancelMeasurement")
    assert answers["MAN.04"] == {"value": "401 V", "notes": custom}
    pointer_click("value_MAN.04")
    photo = visual("measurementPhoto")
    assert photo.scale() == 1 and photo.x() == photo.y() == 0
    field.setProperty("text", "398.2")
    pointer_click("saveMeasurement")
    assert answers["MAN.04"] == {"value": "398,2 V", "notes": custom}

    # Dismissing the keyboard does not blur MAN.11. Scroll without using
    # jumpTo(), which would itself clear the stale focus before opening MAN.13.
    reveal("MAN.11")
    scroll = visual("reportScroll")
    configured = visual("value_MAN.11")
    measured = visual("value_MAN.13")
    for action in ("cancelMeasurement", "saveMeasurement"):
        configured.forceActiveFocus()
        QTest.qWait(80)
        assert configured.hasActiveFocus()
        delta = measured.mapToScene(QPoint(0, 0)).y() - 460
        scroll.setProperty("contentY", scroll.property("contentY") + delta)
        QTest.qWait(60)
        offset = scroll.property("contentY")
        pointer_click("value_MAN.13")
        assert field.hasActiveFocus()
        field.setProperty("text", "28")
        pointer_click(action)
        QTest.qWait(120)
        assert not configured.hasActiveFocus(), action
        assert abs(scroll.property("contentY") - offset) < 1, action
    assert answers["MAN.13"]["value"] == "28 mA"

    for key, raw, expected in (("MAN.13", "23", "23 mA"), ("MAN.14", "30", "30 ms"),
                               ("MAN.16", ">500", ">500"), ("MAN.20", "12,7", "12,7 Ω")):
        reveal(key)
        pointer_click("value_" + key)
        assert js('measurementDialog.visible && !measurementDialog.photo'), key
        if key == "MAN.14":
            field.setProperty("text", "30.1")
            assert not visual("saveMeasurement").isEnabled()
        field.setProperty("text", raw)
        pointer_click("saveMeasurement")
        assert answers[key]["value"] == expected, key

    suggestion = "Não realizado"
    answers["MAN.16"] = dict(value="NA", notes=suggestion, suggested_notes=suggestion)
    lem.changed.emit()
    reveal("MAN.16")
    notes = visual("notes_MAN.16")
    pointer_click("notes_MAN.16")
    assert not notes.hasActiveFocus() and answers["MAN.16"]["notes"] == suggestion
    center = notes.mapToScene(QPoint(50, 20)).toPoint()
    QTest.mousePress(w, Qt.LeftButton, Qt.NoModifier, center)
    QTest.qWait(620)
    QTest.mouseRelease(w, Qt.LeftButton, Qt.NoModifier, center)
    QTest.qWait(60)
    assert notes.hasActiveFocus() and notes.isVisible() and not notes.property("text")
    assert not errors, errors
    print("PASS: persistent photo zoom and pan, typing, reset, cancel/save, units, validation and 500 ms observation hold")
finally:
    delete(engine)

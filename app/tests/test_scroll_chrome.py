# SPDX-License-Identifier: GPL-3.0-only
# Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

"""Android scroll-direction chrome regression, using the shared isolated QML mock.

Run: python app/tests/test_scroll_chrome.py
No real account, API, report or device storage is used.
"""

from pathlib import Path
import copy

mock_source = Path(__file__).with_name("test_report_tabs.py")
# Reuse the real QML engine/mock/helpers without executing that suite's timers.
mock_prefix, marker, _ = mock_source.read_text().partition("def run_tests():")
assert marker, "Shared QML mock entry point changed; update this harness"
exec(compile(mock_prefix, str(mock_source), "exec"))


def wait_for(condition, timeout=1600):
    for _ in range(timeout // 20):
        if condition():
            return
        QTest.qWait(20)
    assert condition(), "Timed out waiting for chrome/scroll state"


def stop_scroll():
    js("activePageScroll.cancelFlick()")
    QTest.qWait(40)


def drag_page(device, start, travel, target):
    # Flickable can consume several touch events before it moves the content.
    initial_y = js("pageScrollOffset()")
    step = max(1, round(travel / 10))
    QTest.touchEvent(w, device).press(0, start, w).commit()
    QTest.qWait(30)
    for distance in range(step, start.y(), step):
        point = start - QPoint(0, distance)
        QTest.touchEvent(w, device).move(0, point, w).commit()
        QTest.qWait(25)
        scrolled = js("pageScrollOffset()") - initial_y
        if scrolled > target:
            return point, scrolled
    raise AssertionError(("Page did not scroll the requested distance", scrolled, target))


def check_page(name, panel_names):
    js(f'page="{name}"')
    QTest.qWait(100)
    js("activePageScroll.contentY=pageScrollOrigin()")
    QTest.qWait(240)
    assert js("chromeAtTop")
    assert js("chromeProgress") == 1
    header_height = js("header.height")
    footer_height = js("appFooter.height")
    panel_heights = [find_visual(w.contentItem(), n).height() for n in panel_names]
    assert all(h > 0 for h in panel_heights), (name, panel_heights)

    # The track spans the whole reading screen; elastic overshoot cannot shrink the thumb.
    assert abs(js("pagePositionBar.height") - js("win.contentItem.height")) < 1
    js("activePageScroll.contentY=pageScrollOrigin()+100")
    QTest.qWait(100)
    thumb = js("pagePositionBar.contentItem.height")
    assert thumb >= 47
    js("activePageScroll.contentY=pageScrollOrigin()+activePageScroll.contentHeight-activePageScroll.height+500")
    QTest.qWait(100)
    assert abs(js("pagePositionBar.contentItem.height")-thumb)<1
    assert abs(js("pagePositionBar.position + pagePositionBar.size")-1)<0.001
    js("activePageScroll.contentY=pageScrollOrigin()-500")
    QTest.qWait(100)
    assert abs(js("pagePositionBar.contentItem.height")-thumb)<1
    assert js("pagePositionBar.position")==0

    # Programmatic positioning (group restore, keyboard focus) is not a gesture.
    js("activePageScroll.contentY=180")
    QTest.qWait(240)
    assert not js("chromeHidden"), name

    # Flickable's public flick() produces the same moving/flicking signals as a swipe.
    js("activePageScroll.flick(0,-1500)")
    wait_for(lambda: 0 < js("chromeProgress") < 1)
    fraction = js("chromeProgress")
    assert 0 < fraction < 1, (name, fraction)
    assert js("header.height") == header_height
    wait_for(lambda: js("chromeProgress") < 0.001)
    stop_scroll()
    assert js("appFooter.height") == footer_height
    assert not js("appFooter.visible")
    assert all(find_visual(w.contentItem(), n).property("opacity") == 0 for n in panel_names)
    assert not find_visual(w.contentItem(), "syncButton").property("enabled")
    assert js("header.height") == header_height
    assert find_visual(w.contentItem(), "accountButton").isVisible()

    # Chrome remains hidden at rest; scrolling upward restores it before reaching the top.
    QTest.qWait(240)
    assert js("chromeHidden"), name
    js("activePageScroll.flick(0,1200)")
    wait_for(lambda: not js("chromeHidden"))
    wait_for(lambda: js("chromeProgress") > 0.999)
    stop_scroll()
    assert js("appFooter.height") == footer_height
    assert all(find_visual(w.contentItem(), n).height() > 0 for n in panel_names)

    # Chrome is now an overlay: no animation frame may resize/reposition the reading area.
    js("activePageScroll.contentY=400;chromeReveal=1")
    QTest.qWait(240)

    def geometry():
        return [
            js("activePageScroll.height"),
            js("activePageScroll.contentHeight"),
            js("activePageScroll.contentY"),
            js("activePageScroll.mapToItem(null,0,0).y"),
            js("pagePositionBar.size"),
            js("pagePositionBar.height"),
            js("pagePositionBar.contentItem.height"),
        ]

    question = find_visual(w.contentItem(), "checkpoint_EST.07") if name == "report" else None
    question_y = question.mapToScene(QPoint(0, 0)).y() if question else None
    baseline = geometry()
    for hidden in [True, False, True, False]:
        js("chromeReveal=" + ("0" if hidden else "1"))
        for _ in range(12):
            QTest.qWait(20)
            current = geometry()
            if question:
                assert (
                    abs(question.mapToScene(QPoint(0, 0)).y() - question_y) < 0.01
                ), "Question drifted during toolbar animation"
            assert all(abs(a - b) < 0.01 for a, b in zip(baseline, current)), (
                name,
                baseline,
                current,
            )
    print(
        "PASS:",
        name,
        "stable viewport, content offset and scroll indicator on every animation frame",
    )

    # Top always reveals, even after a non-gesture jump and even if hidden was set.
    js("chromeReveal=0")
    QTest.qWait(220)
    js("activePageScroll.contentY=pageScrollOrigin()")
    wait_for(lambda: js("chromeProgress") > 0.999)
    assert js("chromeAtTop") and not js("chromeHidden")
    assert js("header.height") == header_height
    print("PASS:", name, "direction, animation, fixed header and always-visible top")


def check_last_observation(view):
    site = next(i for i, section in enumerate(values["sections"]) if section["id"] == "SITE")
    js(f"reportScroll.forceActiveFocus(); selectSection({site})")
    QTest.qWait(120)
    notes = find_visual(w.contentItem(), "notes_SITE.06")
    assert notes.isVisible() and not notes.property("text")

    def editor_top():
        return notes.mapToItem(view, QPoint(0, 0)).y()

    # Focus can precede the Android keyboard. The initial reveal is limited by
    # the end of the report until the keyboard adds its scroll margin.
    js("reportScroll.contentY = reportScroll.contentHeight - reportScroll.height")
    notes.forceActiveFocus()
    QTest.qWait(420)
    bottom = js("reportScroll.editorBottom")
    assert editor_top() + notes.height() > bottom
    view.setProperty("bottomMargin", view.height() - bottom)
    for key in (Qt.Key.Key_T, Qt.Key.Key_Space):
        QTest.qWait(120)
        before = editor_top()
        QTest.keyClick(w, key)
        QTest.qWait(120)
        after = editor_top()
        assert abs(after - before) < 1, (before, after)
        assert before + notes.height() <= bottom
    assert notes.hasActiveFocus() and notes.property("text").lower() == "t "

    # Hiding the keyboard can leave focus in the editor. Reopening it must
    # reveal the same field again without waiting for another focus event.
    view.setProperty("bottomMargin", 0)
    js("reportScroll.returnToBounds()")
    QTest.qWait(420)
    assert editor_top() + notes.height() > bottom
    view.setProperty("bottomMargin", view.height() - bottom)
    QTest.qWait(120)
    assert editor_top() + notes.height() <= bottom
    js("reportScroll.forceActiveFocus()")
    view.setProperty("bottomMargin", 0)
    print("PASS: last observation settles before the first letter")


def check_report_editor():
    original = copy.deepcopy(values["current"])
    js("androidCamera=true; showFeedback=false; sectionPositions=({}); selectSection(0)")
    w.resize(384, 756)
    QTest.qWait(180)
    download = find_visual(w.contentItem(), "downloadAllReportPhotosButton")
    question = find_visual(w.contentItem(), "checkpoint_SEG.01")
    positions = []
    states = [(0, True, False), (1, False, False), (1, True, True),
              (1, True, False), (2, False, False)]
    for revision, dirty, saving in states:
        values["current"].update(revision=revision, dirty=dirty)
        values["saving"] = saving
        lem.changed.emit()
        QTest.qWait(100)
        positions.append(question.mapToScene(QPoint(0, 0)).y())
        assert (download.isVisible() and download.isEnabled()) == (revision > 0)
    assert max(positions) - min(positions) < 1, positions

    pointer_click("toggleNotes_SEG.01")
    notes = find_visual(w.contentItem(), "notes_SEG.01")
    assert notes.hasActiveFocus()
    # The A15 can pan the window before Qt has a keyboard rectangle.
    QTest.qWait(80)
    view = find_visual(w.contentItem(), "reportScroll")
    top = notes.mapToItem(view, QPoint(0, 0)).y()
    assert js("pageTopInset") <= top and top + notes.height() <= view.height() / 2, top

    long_note = "Âncora e ligação à estação / North gate. " * 18
    notes.setProperty("text", long_note)
    notes.setProperty("cursorPosition", len(long_note))
    QTest.qWait(120)
    js("reportScroll.revealEditor(330)")
    QTest.qWait(80)
    cursor = notes.property("cursorRectangle")
    top = notes.mapToItem(view, QPoint(0, 0)).y()
    assert top + cursor.bottom() <= 330
    assert notes.property("text") == long_note
    assert notes.hasActiveFocus()
    check_last_observation(view)
    js("reportScroll.forceActiveFocus(); selectSection(4)")
    QTest.qWait(180)
    measurement = find_visual(w.contentItem(), "value_MAN.13")
    measurement.forceActiveFocus()
    QTest.qWait(100)
    top = measurement.mapToItem(view, QPoint(0, 0)).y()
    assert 0 < top and top + measurement.height() <= view.height() / 2, top
    js("reportScroll.forceActiveFocus(); selectSection(0); reportScroll.contentY=0")
    values["current"] = original
    lem.changed.emit()
    print("PASS: fixed Android question position through sync and editor above the keyboard")


def check_editor_rotation(device):
    original = copy.deepcopy(values["current"])
    w.resize(320, 560)
    js('win.contentItem.SafeArea.additionalMargins.top = 24; jumpTo(3, "EST.02")')
    QTest.qWait(180)
    js("chromeReveal = 0")
    QTest.qWait(240)
    view = find_visual(w.contentItem(), "reportScroll")
    field = find_visual(w.contentItem(), "value_EST.02")

    # Tap below mid-screen with the group bar hidden. The input must move
    # before Android can pan the window to its original position.
    center = QPoint(int(field.width() / 2), int(field.height() / 2))
    delta = field.mapToScene(center).y() - 298
    view.setProperty("contentY", view.property("contentY") + delta)
    QTest.mouseClick(w, Qt.LeftButton, Qt.NoModifier, field.mapToScene(center).toPoint())
    assert field.hasActiveFocus()
    bottom = field.mapToScene(QPoint(0, 0)).y() + field.height()
    assert bottom <= w.height() / 2 - js("touchHeight"), bottom
    QTest.keyClick(w, Qt.Key.Key_E)

    # Back can leave focus in the editor without a visible keyboard. Reflow
    # moves EST.02 out of view if the old pixel offset is retained on rotation.
    w.resize(560, 320)
    QTest.qWait(280)
    top = field.mapToItem(view, QPoint(0, 0)).y()
    assert js("reportScroll.SafeArea.margins.top") == 24
    assert 24 <= top and top + field.height() <= js("reportScroll.editorBottom"), top
    assert field.hasActiveFocus()
    QTest.keyClick(w, Qt.Key.Key_X)
    assert values["current"]["payload"]["answers"]["EST.02"]["value"].lower() == "ex"

    # A deliberate swipe takes precedence over restoring stale focus.
    point, _ = drag_page(device, QPoint(541, 265), 180, 110)
    QTest.qWait(180)
    QTest.touchEvent(w, device).release(0, point, w).commit()
    wait_for(lambda: not view.property("moving"))
    assert field.hasActiveFocus() and field.mapToItem(view, QPoint(0, 0)).y() + field.height() < 0
    offset = view.property("contentY")
    w.resize(600, 340)
    QTest.qWait(200)
    assert abs(view.property("contentY") - offset) < 1

    js("reportScroll.forceActiveFocus(); win.contentItem.SafeArea.additionalMargins.top = 0")
    values["current"] = original
    lem.changed.emit()
    print("PASS: focused report field above the keyboard, safe after rotation, manual scroll retained")


def check_short_report(device):
    original = copy.deepcopy(values["current"])
    identifier = "PCVE-SÉ-02_2026_2ºS_Âncora-North-Ação"
    values["current"].update(identifier=identifier, revision=2, technician="Ângela França / North")
    lem.changed.emit()
    js("androidCamera=true; showFeedback=false; sectionPositions=({}); selectSection(0)")
    view = find_visual(w.contentItem(), "reportScroll")
    footer = find_visual(w.contentItem(), "appFooter")

    # Window sizes after Android system bars on 640×320 and 840×390 screens.
    for width, height in [(603, 272), (791, 342)]:
        w.resize(width, height)
        QTest.qWait(240)
        first = find_visual(w.contentItem(), "checkpoint_SEG.01")
        first_y = first.mapToScene(QPoint(0, 0)).y()
        footer_y = footer.mapToScene(QPoint(0, 0)).y()
        assert footer_y - first_y >= 72, (width, first_y, footer_y)
        pointer_click("sectionTab_SITE")
        assert js("selectedSection") == 1
        pointer_click("sectionTab_SEG")
        assert js("selectedSection") == 0
        pointer_click("reportOptionsButton")
        details = find_visual(w.contentItem(), "compactReportDetails")
        assert details.isVisible() and identifier in details.property("text")
        assert "Ângela França / North" in details.property("text")
        assert find_visual(w.contentItem(), "downloadReportPhotosAction").isVisible()
        js("reportMenu.close()")
        QTest.qWait(180)

        start = QPoint(int(view.width()) - 5, int(footer_y) - 16)
        travel = js("chromeTravel")
        point, _ = drag_page(device, start, travel, travel)
        QTest.touchEvent(w, device).release(0, point, w).commit()
        wait_for(lambda: js("chromeHidden"))
        stop_scroll()
        js("reportScroll.contentY=0; resetScrollChrome()")
        wait_for(lambda: js("chromeAtTop") and js("chromeProgress") > 0.999)

    values["current"].update(owner_id="another", _contract_unavailable="Contrato em eliminação")
    lem.changed.emit()
    QTest.qWait(80)
    assert "Só leitura" in find_visual(w.contentItem(), "compactReportTitle").property("text")
    assert js("compactReportNotice.visible && compactReportNotice.text === 'Contrato em eliminação'")
    values["current"] = original
    lem.changed.emit()
    w.resize(390, 844)
    QTest.qWait(160)
    assert not js("shortReport")
    assert find_visual(w.contentItem(), "reportSaveState").isVisible()
    js("androidCamera=false")
    print("PASS: short landscape report, section tabs, details, read-only notice and touch scrolling")


def run_checks():
    try:
        w.setWidth(390)
        w.setHeight(844)
        w.setProperty("autoHideChrome", True)
        template = copy.deepcopy(values["chargers"][0])
        values["chargers"] = [
            {**copy.deepcopy(template), "id": f"charger-{i}", "external_id": f"ID-{i:03}"}
            for i in range(30)
        ]
        lem.changed.emit()
        QTest.qWait(80)
        # Exercise real page touches above the fixed footer, plus Flickable velocity.
        js('page="report";activePageScroll.contentY=0')
        QTest.qWait(240)
        touch_device = QTest.createTouchDevice()
        view = find_visual(w.contentItem(), "reportScroll")
        start = view.mapToScene(QPoint(int(view.width()) - 5, int(view.height()) - 100)).toPoint()
        travel = js("chromeTravel")
        point, _ = drag_page(touch_device, start, travel, travel)
        QTest.touchEvent(w, touch_device).release(0, point, w).commit()
        wait_for(lambda: js("chromeHidden"))
        stop_scroll()
        print("PASS: touch swipe hides page actions without hiding the main header")
        js("activePageScroll.contentY=0;resetScrollChrome()")
        QTest.qWait(240)
        start = view.mapToScene(QPoint(int(view.width()) - 5, int(view.height()) - 100)).toPoint()
        # Reverse the same touch while the bar is only partially hidden.
        initial_y = js("pageScrollOffset()")
        point, scrolled = drag_page(touch_device, start, travel, travel / 2)
        collapsed = js("chromeProgress")
        assert 0 < collapsed < 1, (scrolled, travel, collapsed)
        reverse = point + QPoint(0, round(scrolled / 2))
        QTest.touchEvent(w, touch_device).move(0, reverse, w).commit()
        wait_for(lambda: collapsed < js("chromeProgress") < 1)
        assert 0 < js("pageScrollOffset()") - initial_y < scrolled
        QTest.touchEvent(w, touch_device).release(0, reverse, w).commit()
        stop_scroll()
        print("PASS: finger reversal smoothly reverses an in-progress collapse")
        check_page("report", ["reportChrome"])
        check_page("catalog", ["contractChrome", "catalogChrome"])
        # The contract tab is now deliberately short. Use the longer accounts
        # workflow to exercise scrolling instead of expecting a short page to hide.
        js("adminArea.currentIndex=2")
        w.setHeight(640)
        check_page("admin", ["contractChrome"])
        w.setHeight(844)
        QTest.qWait(80)

        # A bottom-edge rebound cannot masquerade as a deliberate upward scroll.
        js('page="report"')
        QTest.qWait(100)
        js(
            "activePageScroll.contentY=(pageScrollOrigin())+Math.max(0,activePageScroll.contentHeight-activePageScroll.height);chromeReveal=0"
        )
        QTest.qWait(300)
        stop_scroll()
        js("activePageScroll.contentY+=45;activePageScroll.returnToBounds()")
        QTest.qWait(420)
        assert js("chromeHidden")
        assert find_visual(w.contentItem(), "accountButton").isVisible()
        trigger("accountButton")
        assert js("loginDialog.opened")
        js("loginDialog.close()")
        assert js("chromeHidden"), "Opening a dialog must not reuse its scroll position"

        # A short catalogue has no reason to hide any navigation controls.
        values["chargers"] = [copy.deepcopy(template)]
        lem.changed.emit()
        js('page="catalog"')
        QTest.qWait(300)
        js("activePageScroll.contentY=pageScrollOrigin();activePageScroll.flick(0,-900)")
        QTest.qWait(450)
        stop_scroll()
        assert js("chromeAtTop") and js("chromeProgress") == 1
        print("PASS: bottom overshoot, fixed account action and short catalogue")

        # Navigation/group changes reveal controls without altering any answers.
        js('page="report"')
        QTest.qWait(100)
        js("activePageScroll.contentY=400;chromeReveal=0")
        QTest.qWait(240)
        js("sectionPositions=({1:300});selectSection(4)")
        wait_for(lambda: js("chromeProgress") > 0.999)
        assert not js("chromeHidden")
        check_report_editor()
        check_editor_rotation(touch_device)
        check_short_report(touch_device)

        # Desktop behavior stays fixed, including deliberate scroll movement.
        w.setProperty("autoHideChrome", False)
        js("activePageScroll.contentY=180;activePageScroll.flick(0,-1000)")
        QTest.qWait(320)
        assert js("chromeProgress") == 1
        stop_scroll()
        assert not errors, errors
        print("PASS: group reset and desktop opt-out; no QML warnings")
        app.exit(0)
    except Exception:
        import traceback

        traceback.print_exc()
        print(
            "Debug:",
            js("page"),
            js("chromeHidden"),
            js("chromeProgress"),
            js("activePageScroll.contentY"),
        )
        app.exit(1)


QTimer.singleShot(2400, run_checks)
rc = app.exec()
del engine
sys.exit(rc)

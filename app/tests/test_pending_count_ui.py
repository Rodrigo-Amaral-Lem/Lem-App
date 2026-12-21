# SPDX-License-Identifier: GPL-3.0-only
"""The operation panel shows the current queue independently of catalogue messages."""

from pathlib import Path
from shiboken6 import delete

source = Path(__file__).with_name("test_report_tabs.py")
exec(compile(source.read_text(encoding="utf-8").partition("def run_tests():")[0], str(source), "exec"))


def update_panel(count, state, *, active=False, authenticated=True):
    values.update(pendingReports=count, syncState=state, syncing=active, authenticated=authenticated)
    values["operationStatus"].update(active=active, title=upload_title if active else idle_title)
    lem.changed.emit()
    lem.operationChanged.emit()
    QTest.qWait(40)
    assert find_visual(w.contentItem(), "syncButton").property("text") == f"Sincronizar ({count})"
    assert find_visual(w.contentItem(), "pendingReportsLabel").property("text") == f"{count} report(s) por sincronizar"


values["user"]["role"] = "tech"
values["message"] = "Catálogo atualizado."
idle_title = "Sem transferências em curso"
upload_title = "Report 1 / 1 · verificar dados no servidor · Âncora / Field"
offline = "Sem rede · guardado no dispositivo"
waiting = "A aguardar o início da ordem · guardado no dispositivo"
js('splashActive=false; page="report"; statusDialog.open()')
QTest.qWait(100)
title = find_visual(w.contentItem(), "operationDetailTitle")
for width, height in [(360, 780), (780, 360), (1100, 800)]:
    w.setWidth(width)
    w.setHeight(height)
    update_panel(0, offline)
    assert title.property("text") == idle_title
    for count, state in [(2, offline), (1, waiting), (1, "1 report precisa de atenção")]:
        update_panel(count, state)
        assert title.isVisible() and title.property("text") == state, title.property("text")
        assert not title.property("truncated")
        assert title.mapToScene(QPoint(0, 0)).x() >= 0
        assert title.mapToScene(QPoint(int(title.width()), 0)).x() <= width

    # A previous reason must never replace a live transfer or survive account/queue changes.
    update_panel(1, offline, active=True)
    assert title.property("text") == upload_title
    update_panel(1, waiting, authenticated=False)
    assert title.property("text") == idle_title
    update_panel(0, waiting)
    assert title.property("text") == idle_title

assert not errors, errors
print("PASS: pending count, idle queue reasons and transition to active, signed out and empty states")
delete(engine)

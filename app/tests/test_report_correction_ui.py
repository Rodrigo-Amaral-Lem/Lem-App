# SPDX-License-Identifier: GPL-3.0-only
from pathlib import Path
from shiboken6 import delete
source=Path(__file__).with_name('test_report_tabs.py')
prefix=source.read_text(encoding='utf-8').partition('def run_tests():')[0]
prefix=prefix.replace('Lem = type("Lem", (QObject,), attrs)', '''
history_calls=[]
restore_calls=[]
comparison_calls=[]
attrs["revisionComparisonReady"] = Signal(str, int, int, "QVariantMap", str)
def compareReportRevisions(self, rid, before, after):
    comparison_calls.append((rid, before, after))
attrs["compareReportRevisions"] = Slot(str, int, int)(compareReportRevisions)
def restoreReportRevision(self, rid, base, number):
    restore_calls.append((rid, base, number))
attrs["restoreReportRevision"] = Slot(str, int, int)(restoreReportRevision)
attrs["revisionsLoaded"] = Signal(str, "QVariantList")
def loadReportRevisions(self):
    history_calls.append(True)
    self.revisionsLoaded.emit("report-demo", [
        {"number": 3, "revision": 3, "kind": "restore", "restored_from": 1, "created": "2026-10-03T10:00:00Z", "form_version": 9},
        {"number": 2, "kind": "correction", "created": "2026-10-02T10:00:00Z", "form_version": 10},
        {"number": 1, "kind": "closed", "created": "2026-10-01T10:00:00Z", "form_version": 9}])
attrs["loadReportRevisions"] = Slot()(loadReportRevisions)
correction_calls=[]
date_calls=[]
admin_calls=[]
attrs["adminReportResult"] = Signal(str)
def reportLocalTime(self, value):
    return value
def editClosedTimes(self, rid, revision, first, last):
    admin_calls.append((rid, revision, first, last))
def adminCloseReport(self, rid, revision):
    admin_calls.append((rid, revision))
attrs["reportLocalTime"] = Slot(str, result=str)(reportLocalTime)
attrs["editClosedTimes"] = Slot(str, int, str, str)(editClosedTimes)
attrs["adminCloseReport"] = Slot(str, int)(adminCloseReport)
def beginReportCorrection(self): correction_calls.append(True)
def setCorrectionTimes(self,started,finished): date_calls.append((started,finished)); return True
attrs['beginReportCorrection']=Slot()(beginReportCorrection)
attrs['setCorrectionTimes']=Slot(str,str,result=bool)(setCorrectionTimes)
Lem = type("Lem", (QObject,), attrs)
''')
exec(compile(prefix,str(source),'exec'),globals())
values['authenticated']=True
values['current'].update(status='closed',dirty=False,revision=3)
lem.changed.emit();js('splashActive=false;page="report";reportMenu.open()');QTest.qWait(80)
action=find_visual(w.contentItem(),'correctClosedReportAction')
assert action.isVisible() and action.property('enabled')
history_action = find_visual(w.contentItem(), 'reportHistoryAction')
trigger("reportHistoryAction")
QTest.qWait(80)
assert history_calls and js("historyDialog.opened")
assert js("historyList.count") == 3
assert find_visual(w.contentItem(), "revisionPdf_1").isVisible()
assert find_visual(w.contentItem(), "revisionZip_2").isVisible()
assert w.grabWindow().save(str(PREVIEW_DIR / "revision-history.png"))
assert not find_visual(w.contentItem(), "restoreRevision_3").isVisible()
assert not find_visual(w.contentItem(), "compareRevision_3").isVisible()
trigger("compareRevision_1")
assert comparison_calls == [("report-demo", 1, 3)]
assert js("revisionComparison.opened && revisionComparison.loading")
changes = [
    dict(code="SEG.01", label="Área delimitada de segurança.", field="Resposta",
         category="answer", change="changed", before="NOK", after="OK"),
    dict(code="SEG.01", label="Área delimitada de segurança.", field="Observação",
         category="notes", change="added", before="", after="Ângela — inspeção João / Field"),
    dict(code="SEG.01", label="Área delimitada de segurança.", field="Fotografia",
         category="evidence", change="removed", before="Fachada.png · 2024 bytes · a89c288d10cb", after=""),
    dict(code="MAN.02", label="", field="Pergunta", category="question", change="archived",
         before="MAN.02 · Inspeção visual", after="ANT.001 · Inspeção visual"),
]
def deliver_comparison(before, after, rows, revision=3, error=""):
    data = {"before": before, "after": after, "revision": revision, "changes": rows}
    lem.revisionComparisonReady.emit("report-demo", before, after, data, error)
    QTest.qWait(70)

deliver_comparison(2, 3, [])
assert js("revisionComparison.loading")
deliver_comparison(1, 3, changes)
assert js("revisionComparison.filtered.length") == 4
assert w.grabWindow().save(str(PREVIEW_DIR / "revision-changes.png"))
controls = w.contentItem()
selector = find_visual(controls, "comparisonFilter")
selector.setProperty("currentIndex", 3)
assert js("revisionComparison.filtered.length") == 1
assert js("revisionComparison.filtered[0].after") == "Ângela — inspeção João / Field"
assert w.grabWindow().save(str(PREVIEW_DIR / "revision-notes.png"))
trigger("restoreCompared_1")
assert js("restoreDialog.opened && restoreDialog.number === 1")
trigger("cancelRestore")
assert not restore_calls and js("revisionComparison.opened")
right = find_visual(controls, "comparisonAfter")
right.setProperty("currentIndex", 2)
right.activated.emit(2)
assert not find_visual(controls, "runComparison").property("enabled")
right.setProperty("currentIndex", 1)
right.activated.emit(1)
trigger("runComparison")
assert comparison_calls[-1] == ("report-demo", 1, 2)
deliver_comparison(1, 2, [], error="Revisão indisponível.")
assert js("revisionComparison.errorText.length > 0 && !revisionComparison.comparison")
trigger("runComparison")
deliver_comparison(1, 2, [], revision=4)
assert js("revisionComparison.stale && !revisionComparison.changes.length")
assert not find_visual(controls, "restoreCompared_2").property("enabled")
trigger("runComparison")
deliver_comparison(1, 2, changes)
trigger("restoreCompared_2")
assert js("restoreDialog.number === 2")
trigger("cancelRestore")
trigger("backToHistory")
assert not restore_calls and js("historyDialog.opened && !revisionComparison.comparison")
trigger("restoreRevision_1")
assert js("restoreDialog.opened && restoreDialog.nextNumber === 4")
assert w.grabWindow().save(str(PREVIEW_DIR / "revision-restore.png"))
trigger("cancelRestore")
assert not restore_calls and js("historyDialog.opened")
trigger("restoreRevision_1")
values["current"]["revision"] = 4
lem.currentChanged.emit()
assert not find_visual(w.contentItem(), "confirmRestore").property("enabled")
values["current"]["revision"] = 3
lem.currentChanged.emit()
trigger("confirmRestore")
assert restore_calls == [("report-demo", 3, 1)]
lem.adminReportResult.emit("A revisão mudou. Atualize o report.")
assert js("restoreDialog.opened && restoreDialog.errorText.length > 0")
js("selectedSection=2")
trigger("confirmRestore")
lem.adminReportResult.emit("")
QTest.qWait(60)
assert not js("restoreDialog.opened || historyDialog.opened")
assert js("selectedSection") == 0
assert restore_calls == [("report-demo", 3, 1)] * 2
js("reportMenu.open()")
QTest.qWait(40)
trigger('correctClosedReportAction'); QTest.qWait(40)
assert js('beginCorrectionDialog.opened')
js('beginCorrectionDialog.accept()');assert correction_calls==[True]
for platform,role in [(False,'admin'),(True,'tech')]:
    values['desktopCorrections']=platform; values['user']['role']=role;lem.changed.emit();QTest.qWait(30)
    assert not action.isVisible()
    assert not history_action.isVisible()
values['desktopCorrections']=True;values['user']['role']='admin'
values['current'].update(status='draft',correction={'state':'editing','editor_id':'demo','source_id':'old'})
values['current']['payload'].update(started='2026-10-01T09:00:00+01:00',finished='2026-10-01T11:30:12+01:00')
lem.changed.emit();QTest.qWait(40)
assert js('editing') and js('correctingReport')
js('reportMenu.open()');trigger('correctionDatesAction');QTest.qWait(40)
assert js('correctionStart.text')=='2026-10-01T09:00:00+01:00'
trigger('saveCorrectionDates'); assert len(date_calls)==1
assert not js('correctionDatesDialog.opened')
values['desktopCorrections']=False;lem.changed.emit();QTest.qWait(40)
assert not js('editing')

# Direct actions are also available on mobile. Check role, revision and retry guards.
report = values["current"]
report.pop("correction")
report.update(owner_id="field", technician="Técnico Ângelo · North", dirty=False)
lem.currentChanged.emit()
lem.changed.emit()
js('reportMenu.open()')
QTest.qWait(60)
close_action = find_visual(w.contentItem(), "adminCloseReportAction")
assert close_action.isVisible() and close_action.property("enabled")
report["dirty"] = True
lem.currentChanged.emit()
assert not close_action.property("enabled")
report["dirty"] = False
lem.currentChanged.emit()
trigger("adminCloseReportAction")
QTest.qWait(50)
trigger("confirmAdminReport")
assert admin_calls == [(report["id"], 3)], (admin_calls, errors)
lem.adminReportResult.emit("Checklist incompleta")
assert js("adminReportDialog.errorText") == "Checklist incompleta"
lem.adminReportResult.emit("")
report.update(status="closed", revision=4, started="15/12/2026 10:00:00", finished="15/12/2026 10:30:00")
lem.currentChanged.emit()
js("reportMenu.open()")
QTest.qWait(60)
times_action = find_visual(w.contentItem(), "editClosedTimesAction")
assert times_action.isVisible() and not close_action.isVisible()
trigger("editClosedTimesAction")
QTest.qWait(50)
js('adminEnd.text="15/12/2026 10:40:00"')
trigger("confirmAdminReport")
assert admin_calls[-1] == (report["id"], 4, report["started"], "15/12/2026 10:40:00")
lem.adminReportResult.emit("")
values["user"]["role"] = "tech"
lem.changed.emit()
js("reportMenu.open()")
QTest.qWait(60)
assert not times_action.isVisible()
report["status"] = "draft"
lem.currentChanged.emit()
assert not close_action.isVisible()
assert not errors,errors
print('PASS: comparison, filters, stale responses, revision restore, cancellation, stale view, retry, desktop/admin correction actions, date editing, confirmation and mobile/read-only guards')
delete(engine)

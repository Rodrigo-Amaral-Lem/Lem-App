# SPDX-License-Identifier: GPL-3.0-only
from pathlib import Path
from shiboken6 import delete
source=Path(__file__).with_name('test_report_tabs.py')
prefix=source.read_text(encoding='utf-8').partition('def run_tests():')[0]
prefix=prefix.replace('Lem = type("Lem", (QObject,), attrs)', '''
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
trigger('correctClosedReportAction'); QTest.qWait(40)
assert js('beginCorrectionDialog.opened')
js('beginCorrectionDialog.accept()');assert correction_calls==[True]
for platform,role in [(False,'admin'),(True,'tech')]:
    values['desktopCorrections']=platform; values['user']['role']=role;lem.changed.emit();QTest.qWait(30)
    assert not action.isVisible()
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
print('PASS: desktop/admin correction actions, date editing, confirmation and mobile/read-only guards')
delete(engine)

# SPDX-License-Identifier: GPL-3.0-only
# Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

"""Real QML manual assessments, N/A notes, scoped copy locks and multi-file pickers."""
from pathlib import Path
source=Path(__file__).with_name('test_report_tabs.py')
exec(compile(source.read_text().partition('def run_tests():')[0],str(source),'exec'))

def check_copy_controls():
    def enabled(name):
        return find_visual(w.contentItem(), name).isEnabled()

    def select(index):
        js(f"selectSection({index})")
        QTest.qWait(40)

    def update(**changes):
        values.update(changes)
        lem.changed.emit()
        QTest.qWait(30)

    copy_color = find_visual(w.contentItem(), "copyMeasurementsGroup").property("selectedColor")
    assert copy_color != w.property("brandPrimary")
    for section, action, scope in ((4, "copyMeasurementsGroup", "MAN"), (2, "copyQveGroup", "QVE")):
        select(section)
        assert find_visual(w.contentItem(), action).property("selectedColor") == copy_color
        # A transfer on another report should leave the current report available.
        update(downloadingPhotos=True, currentReportDownloadingPhotos=False)
        trigger(action)
        assert js("qveCopyDialog.scope") == scope
        assert enabled("confirmGroupCopy")
        update(currentReportDownloadingPhotos=True)
        assert not enabled(action) and not enabled("confirmGroupCopy")
        js("qveCopyDialog.accept()")
        assert not measurement_copy_calls and not qve_copy_calls
        update(downloadingPhotos=False, currentReportDownloadingPhotos=False)
        trigger(action)
        update(refreshing=True)
        assert not enabled(action) and not enabled("confirmGroupCopy")
        update(refreshing=False)
        assert enabled("confirmGroupCopy")
        trigger("cancelGroupCopy")

    select(4)
    trigger("copyMeasurementsGroup")
    trigger("confirmGroupCopy")
    assert measurement_copy_calls == ["other-report"]
    update(copyingGroup="MAN")
    assert not enabled("copyMeasurementsGroup")
    assert not enabled("checkpoint_MAN.04") and not enabled("checkpoint_MAN.20")
    assert enabled("checkpoint_MAN.19")
    select(3)
    assert enabled("checkpoint_EST.01")

    select(2)
    trigger("copyQveGroup")
    trigger("confirmGroupCopy")
    assert qve_copy_calls == ["other-report"]
    update(queuedCopyGroup="QVE")
    assert not enabled("copyQveGroup") and not enabled("checkpoint_QVE.01")
    select(4)
    assert not enabled("copyMeasurementsGroup") and not enabled("checkpoint_MAN.04")

    update(copyingGroup="QVE", queuedCopyGroup="")
    trigger("copyMeasurementsGroup")
    trigger("confirmGroupCopy")
    assert measurement_copy_calls == ["other-report", "other-report"]
    update(queuedCopyGroup="MAN")
    assert not enabled("copyMeasurementsGroup")
    assert not enabled("checkpoint_MAN.04") and not enabled("checkpoint_MAN.20")
    assert enabled("checkpoint_MAN.11") and enabled("checkpoint_MAN.19")
    update(copyingGroup="", queuedCopyGroup="")
    assert enabled("copyMeasurementsGroup") and enabled("checkpoint_MAN.04")


def checks():
 try:
    w.setProperty('splashActive',False);w.setWidth(390);w.setHeight(844)
    js('selectSection(4)');QTest.qWait(50)
    for number in range(16,21):
        key=f'MAN.{number:02d}'
        trigger('answer_'+key+'_OK');assert values['current']['payload']['answers'][key].get('assessment')=='OK'
        trigger('answer_'+key+'_NOK');assert values['current']['payload']['answers'][key].get('assessment')=='NOK'
        assert find_visual(w.contentItem(),'notes_'+key).isVisible()
    assert js('Measurements.format("MAN.18","OK")')=='OK'
    assert js('Measurements.format("MAN.18","NOK")')=='NOK'
    assert js('Measurements.format("MAN.18","124,4")')=='124,4 Ω'
    check_copy_controls()
    js('selectSection(5)');QTest.qWait(30)
    assert not js('lem.sections.some(s => s.items.some(i => ["EST.06","CARG.05"].includes(i.id)))')
    for key in ('CARG.01.01',):
        trigger('answer_'+key+'_NA');QTest.qWait(20)
        assert find_visual(w.contentItem(),'notes_'+key).isVisible()
        assert js(f'itemIssues(lem.sections[5].items.find(i=>i.id==="{key}")).join()').find('N/A')>=0
        lem.answer(key,'NA','Sem veículo compatível');QTest.qWait(20)
        assert js(f'itemIssues(lem.sections[5].items.find(i=>i.id==="{key}")).length')==0
        lem.answer(key,'OK','');QTest.qWait(20)
        assert 'fotografia' in js(f'itemIssues(lem.sections[5].items.find(i=>i.id==="{key}")).join()')
    assert js('photoDialog.fileMode === FileDialog.OpenFiles')
    assert js('videoDialog.fileMode === FileDialog.OpenFiles')
    assert not errors,errors
    print('PASS: MAN.16-20 manual OK/NOK, N/A observation/photo rules, measurement copy action, scoped editing and multi-file picker modes')
    from shiboken6 import delete
    delete(engine);app.exit(0)
 except Exception:
    import traceback;traceback.print_exc();app.exit(1)
QTimer.singleShot(100,checks)
sys.exit(app.exec())

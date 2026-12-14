# SPDX-License-Identifier: GPL-3.0-only
"""Exercise catalogue recycling, literal labels, progress bindings and preview teardown."""
from pathlib import Path
from shiboken6 import delete, getCppPointer

source = Path(__file__).with_name('test_report_tabs.py')
exec(compile(source.read_text().partition('def run_tests():')[0], str(source), 'exec'))
try:
    js('splashActive=false; page="catalog"; showFeedback=false')
    w.setWidth(390)
    w.setHeight(844)
    values['chargers'] = [dict(id=f'perf-{i}', external_id=f'PCVE-{i}',
        details=dict(address=f'<b>Rua {i}</b>', serial=str(i)), reports=[])
        for i in range(150)]
    lem.chargersChanged.emit()
    QTest.qWait(150)
    assert js('chargerList.count') == 150
    identities = {}
    def record_cards(item):
        if item.objectName().startswith("chargerCard_perf-"):
            identities.setdefault(getCppPointer(item)[0], set()).add(item.objectName())
        for child in item.childItems():
            record_cards(child)
    for index in [0, 40, 80, 120, 0]:
        js(f'chargerList.positionViewAtIndex({index}, ListView.Beginning)')
        QTest.qWait(100)
        card = find_visual(w.contentItem(), f'chargerCard_perf-{index}')
        assert card is not None
        record_cards(w.contentItem())
        label = find_visual(card, f'chargerAddress_perf-{index}')
        assert f'<b>Rua {index}</b>' in label.property('text')
        # QML enum comparison avoids Python enum conversion differences.
        assert js(f'chargerList.itemAtIndex({index}).modelData.id') == f'perf-{index}'
    # Inspect the common label type through its actual instantiated label.
    expression = QQmlExpression(QQmlEngine.contextForObject(label), label,
                               'textFormat === Text.PlainText')
    assert expression.evaluate()[0]
    assert js('chargerList.reuseItems')
    assert any(len(rows) > 1 for rows in identities.values()), 'No card was recycled'
    assert w.grabWindow().save(str(PREVIEW_DIR / 'visual-catalogue.png'))
    print('Catalogue screenshot:', PREVIEW_DIR / 'visual-catalogue.png')

    # Each matching ID appears once, even with multiple reports of either status.
    for index, status in enumerate(('draft', 'closed')):
        values['chargers'][index]['reports'] = [dict(id=f'report-{index}', status=status)]
    values['chargers'][2]['reports'] = [
        dict(id='pending', status='closed', dirty=True),
        dict(id='other', status='draft'),
        dict(id='another', status='draft'),
    ]
    values['chargers'][0]['details']['address'] = 'Âncora São João · Service Bay, Praça Ágil'
    lem.chargersChanged.emit()
    QTest.qWait(100)
    js('chargerList.positionViewAtBeginning()')
    QTest.qWait(250)
    def filter_totals():
        return {
            key: find_visual(w.contentItem(), 'catalogReportFilterButton_' + key).property('total')
            for key in ('allIds', 'closed', 'withoutReports', 'draft', 'withReports')
        }

    def select_filter(key, expected=None):
        pointer_click('catalogReportFilterButton')
        if expected is not None:
            assert filter_totals() == expected, filter_totals()
        pointer_click('catalogReportFilterButton_' + key)
        assert js('catalogReportFilter') == key

    def filtered_ids():
        return js('catalogRows.map(c => c.id).join(",")')

    totals = dict(allIds=150, closed=2, withoutReports=147, draft=2, withReports=3)
    select_filter('withReports', totals)
    assert filtered_ids() == 'perf-0,perf-1,perf-2'
    select_filter('closed')
    assert filtered_ids() == 'perf-1,perf-2'
    assert js('catalogRows[1].reports.length') == 3
    select_filter('draft')
    assert filtered_ids() == 'perf-0,perf-2'
    js('search.text="SÃO JOÃO · service bay, praça ágil"')
    QTest.qWait(250)
    assert filtered_ids() == 'perf-0'
    # Counts describe the contract even when the query matches only one ID.
    select_filter('closed', totals)
    assert js('chargerList.count') == 0
    pointer_click('catalogReportFilterButton')
    values['chargers'][0]['reports'][0].update(status='closed', dirty=True)
    lem.chargersChanged.emit()
    QTest.qWait(100)
    assert filtered_ids() == 'perf-0'
    assert filter_totals() == dict(totals, closed=3, draft=1)
    pointer_click('catalogReportFilterButton_withoutReports')
    assert js('chargerList.count') == 0
    values['chargers'][0]['reports'] = []
    lem.chargersChanged.emit()
    QTest.qWait(100)
    assert filtered_ids() == 'perf-0'
    pointer_click('clearCatalogSearch')
    QTest.qWait(250)
    assert js('chargerList.count') == 148
    select_filter('allIds', dict(allIds=150, closed=2, withoutReports=148, draft=1, withReports=2))
    assert js('chargerList.count') == 150

    # Returning to portrait adds the catalogue title above the search row.
    # When the list was at the top the first ID must still be fully visible.
    values['desktopExports'] = False
    values['chargers'][0]['reports'] = [dict(id='new-draft', status='draft')]
    lem.changed.emit()
    js('androidCamera=true')
    w.resize(568, 320)
    QTest.qWait(200)
    select_filter('draft')
    assert filtered_ids() == 'perf-0,perf-2'
    w.resize(320, 568)
    QTest.qWait(200)
    assert js('chargerList.itemAtIndex(0).y - chargerList.contentY >= pageTopInset - 1')
    js('androidCamera=false')
    w.resize(390, 844)

    js('page="report"')
    before = js('totalAnswered()')
    item = next(i for s in values['sections'] for i in s['items']
                if not values['current']['payload']['answers'].get(i['id'], {}).get('value'))
    lem.answer(item['id'], 'OK', '')
    QTest.qWait(50)
    assert js('totalAnswered()') == before + 1
    assert js('totalItems()') == sum(len(s['items']) for s in values['sections'])
    fixture = PREVIEW_DIR / 'preview.png'
    image = QImage(64, 48, QImage.Format.Format_RGB32)
    image.fill(QColor('#00a6bb'))
    assert image.save(str(fixture))
    js('photoPreview.photoSource=' + json.dumps(QUrl.fromLocalFile(str(fixture)).toString()) + ';photoPreview.open()')
    QTest.qWait(100)
    js('photoPreview.close()')
    QTest.qWait(250)
    assert js('photoPreview.photoSource.toString()') == ''
    assert not errors, errors
    print('PASS: 150 catalogue rows, scroll/rebind, literal labels, reactive progress and preview teardown')
finally:
    delete(engine)

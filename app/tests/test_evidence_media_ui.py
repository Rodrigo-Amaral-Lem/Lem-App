# SPDX-License-Identifier: GPL-3.0-only
# Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

"""Photo preview and editor at Android/desktop sizes, using a mock backend.

Native data-safety tests separately verify image pixels and persistence.
"""
from pathlib import Path
from PySide6.QtGui import QWheelEvent
from shiboken6 import delete

source = Path(__file__).with_name("test_report_tabs.py")
prefix = source.read_text().partition("def run_tests():")[0]
# Offscreen Windows has no platform font default and can choose a symbol font.
# Load the installed UI font so screenshots and touch layouts remain readable.
prefix = prefix.replace('app = QGuiApplication(sys.argv)', '''
app = QGuiApplication(sys.argv)
if os.name == "nt":
    from PySide6.QtGui import QFont, QFontDatabase
    font_path = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts/segoeui.ttf"
    if font_path.exists():
        font_id = QFontDatabase.addApplicationFont(str(font_path))
        families = QFontDatabase.applicationFontFamilies(font_id)
        if families:
            app.setFont(QFont(families[0], 10))
''')
prefix = prefix.replace('Lem = type("Lem", (QObject,), attrs)', '''
edits = []
accept_edits = True

def editPhoto(self, photo_id, turns, x, y, width, height):
    edits.append((photo_id, turns, x, y, width, height))
    return accept_edits

attrs["editPhoto"] = Slot(str, int, float, float, float, float, result=bool)(editPhoto)
video_calls = []

def takeVideo(self, key): video_calls.append(key)
attrs["takeVideo"] = Slot(str)(takeVideo)
attrs["openVideo"] = Slot(str)(lambda self, key: None)
attachment_calls = []
signature_imports = []

def attachMany(self, checkpoint, urls):
    attachment_calls.append((values["current"]["id"], checkpoint, [url.toString() for url in urls]))

def importSignature(self, checkpoint, url):
    signature_imports.append((values["current"]["id"], checkpoint, url.toString()))
    return True

attrs["attachMany"] = Slot(str, "QVariantList")(attachMany)
attrs["importSignature"] = Slot(str, QUrl, result=bool)(importSignature)
Lem = type("Lem", (QObject,), attrs)''')
exec(compile(prefix, str(source), "exec"), globals())
station_section = next(i for i, section in enumerate(values["sections"]) if section["id"] == "EST")
js('splashActive=false; page="report"; selectSection(' + str(station_section) + ')')
fixture = QImage(640, 480, QImage.Format.Format_RGB32)
fixture.fill(QColor('#00abc0'))
# An asymmetric image makes clockwise direction visible in saved screenshots.
for y in range(100):
    for x in range(200):
        fixture.setPixelColor(x, y, QColor('#e57c32'))
path = PREVIEW_DIR / 'edit.png'
assert fixture.save(str(path))
values['current']['photos'] = [
    dict(id='picture', checkpoint='EST.01', mime='image/png', path=QUrl.fromLocalFile(str(path)).toString(), uploaded=False),
    dict(id='movie', checkpoint='EST.01', mime='video/mp4', path='file:///tmp/example.mp4', uploaded=False),
]
lem.changed.emit()
QTest.qWait(200)
assert js('photographsFor("EST.01").length') == 1


touchscreen = QTest.createTouchDevice()


def open_photo_preview():
    trigger('enlargePhoto_picture')
    image = find_visual(w.contentItem(), 'photoPreviewImage')
    assert image and image.parentItem().clip()
    for _ in range(80):
        if image.property('paintedWidth') > 0:
            break
        QTest.qWait(25)
    assert image.property('paintedWidth') > 0
    assert image.scale() == 1 and image.x() == image.y() == 0
    return image


def check_photo_pinch():
    image = open_photo_preview()
    # Pick a detail away from both centre lines, including on letterboxed photos.
    detail = QPoint(round(image.width() / 2 - image.property('paintedWidth') / 8),
                    round(image.height() / 2 + image.property('paintedHeight') / 8))
    centre = image.mapToScene(detail).toPoint()

    def touch(action, radius, shift=QPoint(0, 0)):
        event = QTest.touchEvent(w, touchscreen)
        for finger, offset in enumerate((-radius, radius)):
            getattr(event, action)(finger, centre + shift + QPoint(offset, 0), w)
        event.commit()
        QTest.qWait(25)

    touch('press', 12)
    touch('move', 30)
    touch('move', 70)
    enlarged = image.scale()
    assert enlarged > 1.5 and image.rotation() == 0, enlarged
    assert (image.mapToScene(detail).toPoint() - centre).manhattanLength() <= 2
    touch('move', 45)
    assert 1 < image.scale() < enlarged
    touch('move', 10)
    assert image.scale() == 1 and image.x() == image.y() == 0
    touch('move', 60)
    assert image.scale() > 1
    touch('release', 60)
    assert image.scale() == 1 and image.x() == image.y() == 0
    assert js('photoPreview.opened')

    # A second gesture starts from fit again and follows the moving midpoint.
    shift = QPoint(12, -8)
    touch('press', 12)
    touch('move', 30)
    touch('move', 70, shift)
    assert abs(image.scale() - enlarged) < .01
    assert (image.mapToScene(detail).toPoint() - centre - shift).manhattanLength() <= 2
    touch('release', 70, shift)
    assert image.scale() == 1 and image.x() == image.y() == 0
    pointer_click('closePhotoPreview')
    assert not js('photoPreview.opened')


def check_photo_wheel():
    image = open_photo_preview()
    initial_scroll = js('reportScroll.contentY')
    centre = image.mapToScene(QPoint(round(image.width() / 2), round(image.height() / 2))).toPoint()

    def scroll(position, steps):
        QTest.mouseMove(w, position)
        detail = image.mapFromScene(position)
        wheel = QWheelEvent(position, w.mapToGlobal(position), QPoint(), QPoint(0, 120 * steps),
                            Qt.MouseButton.NoButton, Qt.KeyboardModifier.NoModifier,
                            Qt.ScrollPhase.NoScrollPhase, False)
        app.sendEvent(w, wheel)
        QTest.qWait(25)
        assert wheel.isAccepted() and js('reportScroll.contentY') == initial_scroll
        return image.mapToScene(detail).toPoint()

    first = centre + QPoint(-120, 80)
    second = centre + QPoint(140, -90)
    assert scroll(first, 1) == first
    enlarged = image.scale()
    assert enlarged > 1
    assert scroll(second, 2) == second
    assert image.scale() > enlarged
    assert scroll(second, -1) == second
    assert image.scale() > enlarged
    scroll(centre, -20)
    assert image.scale() == 1 and image.x() == image.y() == 0
    scroll(centre, 20)
    assert image.scale() == 6
    QTest.mousePress(w, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, centre)
    QTest.mouseMove(w, centre + QPoint(30, 30), 20)
    QTest.mouseMove(w, second, 20)
    QTest.mouseRelease(w, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, second)
    assert image.x() > 0 and image.y() < 0
    QTest.mouseMove(w, QPoint(10, 10))
    QTest.qWait(25)
    assert js('photoPreview.opened')
    assert image.scale() == 1 and image.x() == image.y() == 0
    scroll(first, 1)
    assert image.scale() > 1
    js('photoPreview.close()')
    QTest.qWait(100)
    assert image.scale() == 1 and image.x() == image.y() == 0


def check_crop_geometry():
    area = find_visual(w.contentItem(), 'cropImageArea')
    assert area and area.isVisible() and area.width() > 0 and area.height() > 0
    stage = area.parentItem()
    # Handles and expanded touch regions must fit the clipped stage in every orientation.
    for name in ['cropHandle_' + str(n) for n in range(4)] + ['cropTouchArea']:
        item = find_visual(w.contentItem(), name)
        top = item.mapToItem(stage, QPoint(0, 0))
        bottom = item.mapToItem(stage, QPoint(int(item.width()), int(item.height())))
        assert top.x() >= -.01 and top.y() >= -.01, (name, top)
        assert bottom.x() <= stage.width() + .01 and bottom.y() <= stage.height() + .01, (name, bottom)
    return area


def drag(start, end):
    QTest.mousePress(w, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, start.toPoint())
    QTest.mouseMove(w, end.toPoint(), 20)
    QTest.mouseRelease(w, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, end.toPoint())


def toggle_crop():
    box = find_visual(w.contentItem(), 'enablePhotoCrop')
    point = box.mapToScene(QPoint(int(box.width() / 2), int(box.height() / 2)))
    QTest.mouseClick(w, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, point.toPoint())
    QTest.qWait(30)


def check_attachment_picker():
    photo_url = QUrl.fromLocalFile(str(path)).toString()
    clip = Path(__file__).with_name('evidence-clip.mp4').resolve()
    video_url = QUrl.fromLocalFile(str(clip)).toString()

    def gallery(kind, uri):
        js(kind + 'Dialog.selectedFile=' + json.dumps(uri))
        trigger('otherAttachments_EST.01')
        trigger('chooseAttachment' + kind.title())
        assert js(kind + 'Dialog.visible') and not js('reportBackShortcut.enabled')

    def accept_stale(dialog):
        lem.changed.emit()
        js(dialog + '.accept()')
        QTest.qWait(60)
        assert js('attachmentUnavailableDialog.opened')
        assert not attachment_calls and not signature_imports
        js('attachmentUnavailableDialog.close()')
        QTest.qWait(60)

    w.setWidth(360)
    w.setHeight(760)
    js('androidCamera=true')
    gallery('photo', photo_url)
    QTest.keyClick(w, Qt.Key.Key_Back)
    assert js('page === "report"')
    js('photoDialog.reject()')
    assert not attachment_calls and not js('attachmentUnavailableDialog.visible')

    # Accepting an old selection must never add it to another editable draft.
    gallery('photo', photo_url)
    values['current']['id'] = 'another-report'
    accept_stale('photoDialog')
    values['current']['id'] = 'report-demo'
    lem.changed.emit()
    js(f'selectSection({station_section})')
    QTest.qWait(80)
    gallery('video', video_url)
    values['current']['owner_id'] = 'another-tech'
    accept_stale('videoDialog')
    values['current']['owner_id'] = 'demo'
    lem.changed.emit()

    # Changing the active question and background transfers are not reasons
    # to lose a selection for a still-editable item of the same draft.
    gallery('photo', photo_url)
    values['syncing'] = True
    lem.changed.emit()
    js('photoItem="EST.02"; photoDialog.accept()')
    values['syncing'] = False
    lem.changed.emit()
    gallery('video', video_url)
    js('videoDialog.accept()')
    assert attachment_calls == [('report-demo', 'EST.01', [photo_url]), ('report-demo', 'EST.01', [video_url])]
    attachment_calls.clear()

    js('androidCamera=false')
    js('photoDialog.selectedFile=' + json.dumps(photo_url))
    trigger('addPhoto_EST.01')
    js('photoDialog.accept()')
    assert attachment_calls == [('report-demo', 'EST.01', [photo_url])]
    attachment_calls.clear()
    final_section = next(i for i, section in enumerate(values['sections']) if section['id'] == 'FIN')
    js(f'selectSection({final_section})')
    lem.answer('FIN.02', 'Técnico Ângelo / Field', '')
    QTest.qWait(80)
    js('signaturePhotoDialog.selectedFile=' + json.dumps(photo_url))
    trigger('importSignature_FIN.02')
    values['current']['status'] = 'closed'
    accept_stale('signaturePhotoDialog')
    values['current']['status'] = 'draft'
    lem.changed.emit()
    trigger('importSignature_FIN.02')
    js('signaturePhotoDialog.accept()')
    assert signature_imports == [('report-demo', 'FIN.02', photo_url)]
    js(f'selectSection({station_section})')
    QTest.qWait(80)


def check_media_removal():
    for key, title, prompt in [('movie', 'Remover vídeo?', 'Remover o vídeo'),
                               ('picture', 'Remover fotografia?', 'Remover a fotografia')]:
        trigger('removePhoto_' + key)
        assert js('removePhotoDialog.title') == title
        message = find_visual(w.contentItem(), 'removePhotoMessage').property('text')
        assert message.startswith(prompt + ' do item ' + js('questionCode("EST.01")') + '?')
        trigger('cancelRemovePhoto')
        assert not removal_calls and len(values['current']['photos']) == 2

    trigger('removePhoto_movie')
    trigger('confirmRemovePhoto')
    assert removal_calls == ['movie']
    assert [photo['id'] for photo in values['current']['photos']] == ['picture']


check_attachment_picker()
w.setWidth(1100)
w.setHeight(820)
js('androidCamera=false')
QTest.qWait(100)
check_photo_wheel()
check_photo_pinch()

for width, height in [(320, 760), (360, 760), (640, 360), (1100, 820)]:
    w.setWidth(width)
    w.setHeight(height)
    js('androidCamera=true')
    QTest.qWait(100)
    check_photo_pinch()
    actions = [find_visual(w.contentItem(), name + '_EST.01')
               for name in ['addPhoto', 'otherAttachments', 'toggleNotes']]
    assert all(action.width() >= 48 and action.height() >= 48 for action in actions)
    for button in actions:
        left = button.mapToScene(QPoint(0, 0)).x()
        assert left >= 0 and left + button.width() <= width + 1
    if width == 320:
        assert actions[0].y() < actions[1].y() < actions[2].y()
    trigger('otherAttachments_EST.01')
    assert js('attachmentSheet.opened') and js('photoItem') == 'EST.01'
    trigger('recordAttachmentVideo')
    assert not js('attachmentSheet.visible')
    assert video_calls[-1] == 'EST.01'
    assert find_visual(w.contentItem(), 'rotatePhoto_picture') is None
    assert find_visual(w.contentItem(), 'cropPhoto_picture') is None
    editor_button = find_visual(w.contentItem(), 'editPhoto_picture')
    assert editor_button.property('symbol') == 'photoEdit'
    if width == 360:
        # Render the actual Canvas icon for visual inspection, not a substitute asset.
        from PySide6.QtCore import QSize
        icon_preview = editor_button.grabToImage(QSize(176, 176))
        QTest.qWait(80)
        assert icon_preview.saveToFile(str(PREVIEW_DIR / 'photo-edit-button.png'))

    # Rotation alone never requires a crop selection.
    trigger('editPhoto_picture')
    QTest.qWait(150)
    assert js('cropDialog.opened') and js('cropDialog.width') <= width
    assert not js('cropDialog.cropEnabled') and js('cropDialog.quarterTurns') == 0
    assert not find_visual(w.contentItem(), 'cropImageArea').isVisible()
    trigger('rotatePhotoPreview')
    assert js('cropDialog.quarterTurns') == 1
    if width == 360:
        w.grabWindow().save(str(PREVIEW_DIR / "edit-rotate-preview.png"))
    trigger('applyPhotoCrop')
    QTest.qWait(70)
    assert not js('cropDialog.opened')
    assert edits[-1] == ('picture', 1, 0, 0, 1, 1)

    trigger('editPhoto_picture')
    QTest.qWait(150)
    toggle_crop()
    assert js('cropDialog.cropEnabled')
    area = check_crop_geometry()
    # Drag the outer half of the corner; the hit target extends beyond the image.
    drag(area.mapToScene(QPoint(-8, -8)), area.mapToScene(QPoint(int(area.width() * .1), int(area.height() * .1))))
    assert js('cropDialog.leftEdge') > 0 and js('cropDialog.topEdge') > 0
    js('cropDialog.resetSelection()')
    drag(area.mapToScene(QPoint(int(area.width() - 2), int(area.height() - 2))),
         area.mapToScene(QPoint(int(area.width() * .7), int(area.height() * .7))))
    right, bottom = js('cropDialog.rightEdge'), js('cropDialog.bottomEdge')
    assert .5 < right < .9 and .5 < bottom < .9
    trigger('rotatePhotoPreview')
    QTest.qWait(40)
    assert abs(js('cropDialog.leftEdge') - (1 - bottom)) < 1e-8
    assert abs(js('cropDialog.bottomEdge') - right) < 1e-8
    check_crop_geometry()
    if width == 360:
        w.grabWindow().save(str(PREVIEW_DIR / "edit-crop-preview.png"))
    trigger('applyPhotoCrop')
    QTest.qWait(70)
    assert not js('cropDialog.opened')
    assert edits[-1][0:2] == ('picture', 1)
    assert abs(edits[-1][4] - bottom) < 1e-8 and abs(edits[-1][5] - right) < 1e-8

assert not find_visual(w.contentItem(), 'editPhoto_movie').isVisible()

# Portrait/panorama sources in all orientations. Turning crop off saves the whole
# image even if a smaller selection was previously drawn.
for image_width, image_height in [(480, 960), (1600, 200)]:
    extra = QImage(image_width, image_height, QImage.Format.Format_RGB32)
    extra.fill(QColor('#00abc0'))
    extra_path = PREVIEW_DIR / ('edit-' + str(image_width) + '.png')
    assert extra.save(str(extra_path))
    w.setWidth(320)
    w.setHeight(760)
    count_before = len(edits)
    js('cropDialog.photoSource=' + json.dumps(QUrl.fromLocalFile(str(extra_path)).toString()) + ';cropDialog.open()')
    QTest.qWait(200)
    toggle_crop()
    for turn in range(4):
        check_crop_geometry()
        trigger('rotatePhotoPreview')
        QTest.qWait(30)
    assert js('cropDialog.quarterTurns') == 0
    js('cropDialog.rightEdge=.5; cropDialog.bottomEdge=.5')
    toggle_crop()
    trigger('applyPhotoCrop')
    QTest.qWait(70)
    assert len(edits) == count_before + 1 and edits[-1] == ('picture', 0, 0, 0, 1, 1)

trigger('editPhoto_picture')
QTest.qWait(150)
toggle_crop()
trigger('rotatePhotoPreview')
js('cropDialog.rightEdge=.5')
trigger('resetPhotoCrop')
assert not js('cropDialog.cropEnabled') and js('cropDialog.quarterTurns') == 0
assert js('cropDialog.leftEdge') == 0 and js('cropDialog.rightEdge') == 1
count_before = len(edits)
trigger('rotatePhotoPreview')
trigger('cancelPhotoCrop')
QTest.qWait(70)
assert len(edits) == count_before and not js('cropDialog.opened')

# A rejected Save must preserve the open preview, including sync starting or a
# different report becoming current while the editor is open.
trigger('editPhoto_picture')
QTest.qWait(150)
for blocked in ['syncing', 'refreshing', 'attachingFiles', 'currentReportDownloadingPhotos']:
    values[blocked] = True
    lem.changed.emit()
    assert not find_visual(w.contentItem(), 'applyPhotoCrop').isEnabled()
    values[blocked] = False
    lem.changed.emit()
values['current']['id'] = 'another-report'
lem.changed.emit()
assert not js('cropDialog.canApply')
values['current']['id'] = 'report-demo'
lem.changed.emit()
accept_edits = False
trigger('applyPhotoCrop')
QTest.qWait(70)
assert js('cropDialog.opened')
trigger('cancelPhotoCrop')
QTest.qWait(70)

js(f'selectSection({station_section})')
QTest.qWait(80)
check_media_removal()
values['current']['status'] = 'closed'
lem.changed.emit()
QTest.qWait(70)
edit_button = find_visual(w.contentItem(), 'editPhoto_picture')
assert edit_button is None or not edit_button.isVisible()
assert not errors, errors
print('PASS: report-bound gallery and signature selections, cancelled and confirmed photo/video removal')
print('PASS: temporary photo pinch and wheel zoom, mouse drag, unified editor, optional crop, rotation/crop gestures, all orientations, cancel/reset, guarded Save, image/draft controls')
print('Previews:', PREVIEW_DIR)
delete(engine)

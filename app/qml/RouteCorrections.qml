// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property var routePlanner
    property bool expanded: false
    readonly property var records: routePlanner.view.corrections || []
    property string stepId: ""
    property string eventKey: ""
    property string locationName: ""
    property string previous: ""
    property string initialStamp: ""
    property int baseRevision: 0
    property bool pending: false
    property string errorMessage: ""
    property string lastPayload: ""
    property string requestId: ""
    onVisibleChanged: if (!visible && dialog && dialog.opened) reset()

    component Detail: Label {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    function stamp(value) {
        if (!value) return "anulado"
        return value.slice(0,10) + " · " + value.slice(11,19) + " " + value.slice(-6)
    }
    function lastChange(id, key) {
        return records.slice().reverse().find(change => change.step === id && change.event === key)
    }
    function canRestore(step, key) {
        const last = lastChange(step.id, key)
        return !!last && !last.after && last.point.id === step.place
    }
    function reset() {
        dialog.close()
        pending = false
        expanded = false
        reason.text = ""
        errorMessage = ""
    }
    function begin(step, key, actual) {
        const last = lastChange(step.id, key)
        previous = actual[key + "_local"] || ""
        initialStamp = previous || last.before_local || last.original_local
        stepId = step.id
        eventKey = key
        locationName = (actual.point || last.point).name
        baseRevision = routePlanner.view.revision
        day.text = initialStamp.slice(0,10)
        time.text = initialStamp.slice(11,19)
        reason.text = ""
        operation.currentIndex = 0
        errorMessage = ""
        lastPayload = ""
        pending = false
        dialog.open()
    }
    function submit() {
        const cancel = previous && operation.currentIndex === 1
        const entered = day.text.trim() + "T" + time.text.trim()
        // Reinstating an entry at its prior time also restores its exact instant at a clock change.
        const at = cancel ? null : entered === initialStamp.slice(0,19) ? initialStamp : entered
        const body = {revision:baseRevision, step:stepId, event:eventKey, reason:reason.text.trim(), at:at}
        const encoded = JSON.stringify(body)
        if (encoded !== lastPayload) {
            requestId = routePlanner.controller.newOrderId()
            lastPayload = encoded
        }
        body.request_id = requestId
        errorMessage = ""
        pending = routePlanner.call("correction", body)
        if (!pending) errorMessage = routePlanner.errorText
    }
    function finished(error) {
        pending = false
        errorMessage = error || ""
        if (!error) {
            dialog.close()
            expanded = true
        }
    }

    Button {
        visible: panel.records.length > 0
        Layout.fillWidth: true
        text: (panel.expanded ? "Ocultar correções" : "Histórico de correções") + " (" + panel.records.length + ")"
        onClicked: panel.expanded = !panel.expanded
    }
    Repeater {
        model: panel.expanded ? panel.records.slice().reverse() : []
        delegate: Frame {
            required property var modelData
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                Detail { font.bold: true; text: (modelData.event === "arrived" ? "Chegada · " : "Saída · ") + modelData.point.name }
                Detail { text: "Original · " + panel.stamp(modelData.original_local) + " · " + modelData.original_name }
                Detail { visible: modelData.before !== modelData.original; text: "Anterior · " + panel.stamp(modelData.before_local) }
                Detail { text: modelData.after ? "Hora corrigida · " + panel.stamp(modelData.after_local) : "Registo anulado" }
                Detail { text: "Correção · " + modelData.actor_name + " · " + panel.stamp(modelData.recorded_local) }
                Detail { text: "Motivo · " + modelData.reason }
            }
        }
    }

    Dialog {
        id: dialog
        parent: Overlay.overlay
        modal: true
        anchors.centerIn: parent
        width: Math.min(480, parent ? parent.width - 20 : 320)
        height: Math.min(parent ? parent.height - 18 : 480,
                         form.implicitHeight + topPadding + bottomPadding
                         + (header ? header.implicitHeight : 48) + (footer ? footer.implicitHeight : 48) + 16)
        title: (panel.previous ? "Corrigir " : "Repor ") + (panel.eventKey === "arrived" ? "chegada" : "saída")
        closePolicy: panel.pending ? Popup.NoAutoClose : Popup.CloseOnEscape
        contentItem: ScrollView {
            id: scroll
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                id: form
                width: scroll.availableWidth
                spacing: 8
                Detail { font.bold: true; text: panel.locationName }
                Detail { text: panel.previous ? "Hora em vigor · " + panel.stamp(panel.previous) : "Registo anulado" }
                ComboBox {
                    id: operation
                    Layout.fillWidth: true
                    visible: !!panel.previous
                    enabled: !panel.pending
                    model: ["Acertar a hora", "Anular registo"]
                    Accessible.name: "Tipo de correção"
                }
                Detail {
                    visible: !panel.previous || operation.currentIndex === 0
                    text: "Nova data e hora · Portugal continental"
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: !panel.previous || operation.currentIndex === 0
                    TextField { id: day; Layout.fillWidth: true; Layout.preferredWidth: 105; placeholderText: "AAAA-MM-DD"; Accessible.name: "Data corrigida"; maximumLength: 10; enabled: !panel.pending }
                    TextField { id: time; Layout.fillWidth: true; Layout.preferredWidth: 100; placeholderText: "HH:MM:SS"; Accessible.name: "Hora corrigida"; maximumLength: 14; enabled: !panel.pending }
                }
                Detail {
                    visible: !!panel.previous && operation.currentIndex === 1
                    text: panel.stepId === "end" ? "A chegada final ficará por confirmar. A anulação ficará no histórico." :
                                                   "A marcação deixará de contar como realizada. A anulação ficará no histórico."
                }
                Detail { text: "Motivo da correção (obrigatório)" }
                TextArea {
                    id: reason
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(70, implicitHeight)
                    wrapMode: TextEdit.Wrap
                    enabled: !panel.pending
                    Accessible.name: "Motivo da correção"
                }
                Detail { visible: reason.text.length > 2000; text: "O motivo pode ter até 2000 caracteres."; color: "#9b3431" }
                Detail { visible: !!panel.errorMessage; text: panel.errorMessage; color: "#9b3431" }
                Button {
                    visible: !!panel.errorMessage
                    Layout.fillWidth: true
                    text: "Voltar ao histórico atualizado"
                    onClicked: { dialog.close(); panel.routePlanner.refreshView() }
                }
            }
        }
        footer: DialogButtonBox {
            Button { text: "Cancelar"; implicitHeight: 46; enabled: !panel.pending; onClicked: dialog.close() }
            Button {
                implicitHeight: 46
                text: panel.previous && operation.currentIndex === 1 ? "Confirmar anulação" : "Guardar correção"
                enabled: !panel.pending && reason.text.trim().length > 0 && reason.text.length <= 2000
                    && ((panel.previous && operation.currentIndex === 1)
                        || (/^\d{4}-\d\d-\d\d$/.test(day.text.trim()) && /^\d\d:\d\d(:\d\d)?([+-]\d\d:\d\d)?$/.test(time.text.trim())
                            && (!panel.previous || day.text.trim() + "T" + time.text.trim() !== panel.initialStamp.slice(0,19))))
                onClicked: panel.submit()
            }
        }
    }
}

// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
import QtQuick.Controls.Basic as Base
import QtQuick.Layouts

Base.Dialog {
    id: dialog
    objectName: "revisionComparison"
    required property var client
    required property var history
    property var choices: []
    property var comparison: null
    property string errorText: ""
    property bool loading: false
    readonly property int first: choices[left.currentIndex]?.number || 0
    readonly property int second: choices[right.currentIndex]?.number || 0
    readonly property bool distinct: first > 0 && second > 0 && first !== second
    readonly property bool stale: !!comparison && comparison.revision !== history.baseRevision
    readonly property var changes: comparison?.changes || []
    readonly property var categories: ["", "question", "answer", "notes", "evidence", "report"]
    readonly property var filtered: filter.currentIndex > 0
        ? changes.filter(item => item.category === categories[filter.currentIndex]) : changes

    title: "Comparar revisões"
    modal: true
    anchors.centerIn: parent
    width: Math.min(960, parent.width - 32)
    height: Math.min(750, parent.height - 32)
    padding: 18
    background: Rectangle { radius: 12; color: "#f4f6f7"; border.color: "#71828b" }

    function showPair(firstIndex, secondIndex) {
        choices = history.revisions.map((row, i) => ({
            number: row.number,
            label: "Revisão " + row.number + (i === 0 ? " · Atual" : "")
                   + " · " + Qt.formatDateTime(new Date(row.created), "dd/MM/yyyy HH:mm")
        }));
        left.currentIndex = firstIndex;
        right.currentIndex = secondIndex;
        open();
        compare();
    }
    function clearResults() {
        comparison = null;
        errorText = "";
        filter.currentIndex = 0;
    }
    function compare() {
        if (!distinct || !history.permitted || loading) return;
        clearResults();
        loading = true;
        client.compareReportRevisions(history.reportId, first, second);
    }
    onClosed: {
        loading = false;
        clearResults();
        choices = [];
    }
    Connections {
        target: dialog.client
        ignoreUnknownSignals: true
        function onRevisionComparisonReady(reportId, before, after, data, error) {
            if (!dialog.visible || !dialog.loading || !dialog.history.permitted
                    || reportId !== dialog.history.reportId || before !== dialog.first || after !== dialog.second) return;
            dialog.loading = false;
            dialog.errorText = error;
            if (!error) dialog.comparison = data;
        }
    }

    component Caption: Base.Label {
        textFormat: Text.PlainText
        color: "#263238"
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.minimumWidth: 0
    }
    component Selector: Base.ComboBox {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        implicitHeight: 44
        model: dialog.choices
        textRole: "label"
        enabled: !dialog.loading
        onActivated: dialog.clearResults()
    }
    component Value: ColumnLayout {
        required property int number
        required property string value
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.alignment: Qt.AlignTop
        spacing: 4
        Caption {
            text: "Revisão " + parent.number
            font.pixelSize: 13
            color: "#52616a"
        }
        Caption {
            text: parent.value || "—"
            font.bold: false
        }
    }
    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            spacing: 10
            Caption { text: "De"; Layout.fillWidth: false }
            Selector { id: left; objectName: "comparisonBefore"; Accessible.name: "Revisão inicial" }
            Caption { text: "Para"; Layout.fillWidth: false }
            Selector { id: right; objectName: "comparisonAfter"; Accessible.name: "Revisão final" }
            TaskButton {
                objectName: "runComparison"
                text: "Comparar"
                primary: true
                Layout.fillWidth: false
                Layout.preferredWidth: 118
                enabled: dialog.distinct && !dialog.client.busy && !dialog.loading
                onClicked: dialog.compare()
            }
        }
        RowLayout {
            visible: !!dialog.comparison
            Caption {
                text: dialog.changes.length === 1 ? "1 alteração" : dialog.changes.length + " alterações"
                font.bold: true
            }
            Base.ComboBox {
                id: filter
                objectName: "comparisonFilter"
                Accessible.name: "Filtrar alterações"
                implicitHeight: 40
                Layout.preferredWidth: 208
                model: ["Todas as alterações", "Perguntas", "Respostas", "Observações", "Evidências", "Dados do report"]
                onCurrentIndexChanged: list.positionViewAtBeginning()
            }
        }
        Caption {
            visible: dialog.stale
            text: "O report mudou. Atualize o histórico antes de restaurar uma revisão."
            color: "#a12626"
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Caption {
                anchors.centerIn: parent
                width: parent.width - 24
                horizontalAlignment: Text.AlignHCenter
                visible: !dialog.filtered.length
                color: dialog.errorText ? "#a12626" : "#52616a"
                text: dialog.errorText || (dialog.loading ? "A comparar revisões…"
                      : !dialog.distinct ? "Selecione duas revisões diferentes."
                      : !dialog.comparison ? "Selecione Comparar para ver as alterações."
                      : !dialog.changes.length ? "Sem diferenças nas perguntas, respostas, observações, evidências ou datas."
                      : "Sem alterações nesta categoria.")
            }
            ListView {
                id: list
                objectName: "comparisonChanges"
                anchors.fill: parent
                clip: true
                spacing: 10
                model: dialog.filtered
                onModelChanged: positionViewAtBeginning()
                Base.ScrollBar.vertical: Base.ScrollBar {}
                delegate: Rectangle {
                    id: card
                    required property var modelData
                    readonly property string change: modelData.change
                    width: list.width - 14
                    implicitHeight: content.implicitHeight + 28
                    radius: 10
                    border.color: "#c7d3d9"
                    color: "white"
                    ColumnLayout {
                        id: content
                        x: 16
                        y: 14
                        width: parent.width - 32
                        spacing: 8
                        RowLayout {
                            Caption {
                                text: [card.modelData.code, card.modelData.field].filter(Boolean).join(" · ")
                                color: "#006979"
                                font.bold: true
                            }
                            Caption {
                                Layout.fillWidth: false
                                font.bold: true
                                color: card.change === "removed" ? "#a12626" : card.change === "added" ? "#256b48" : "#52616a"
                                text: ({"added": "Adição", "removed": "Remoção", "changed": "Alteração",
                                        "archived": "Passou para o histórico", "reactivated": "Voltou à checklist"})[card.change]
                            }
                        }
                        Caption {
                            text: card.modelData.label
                            visible: !!text
                            font.bold: true
                        }
                        Rectangle { Layout.fillWidth: true; height: 1; color: "#e1e9ed" }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: card.width < 540 ? 1 : 2
                            columnSpacing: 20
                            Value { number: dialog.first; value: card.modelData.before }
                            Value { number: dialog.second; value: card.modelData.after }
                        }
                    }
                }
            }
        }
        RowLayout {
            TaskButton {
                text: "Voltar ao histórico"
                objectName: "backToHistory"
                onClicked: dialog.close()
            }
            Repeater {
                model: dialog.comparison ? [dialog.first, dialog.second] : []
                TaskButton {
                    required property int modelData
                    objectName: "restoreCompared_" + modelData
                    visible: modelData !== dialog.choices[0]?.number
                    enabled: !dialog.stale && dialog.history.canRestore
                    text: "Restaurar revisão " + modelData + "…"
                    onClicked: dialog.history.confirmRestore(modelData)
                }
            }
        }
    }
}

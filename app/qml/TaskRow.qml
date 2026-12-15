// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
import QtQuick.Controls.Basic as Base
import QtQuick.Layouts

// Whole-row target for destinations and records. Keep identifiers and notes literal.
Base.ItemDelegate {
    id: row
    property string description: ""
    property string status: ""
    property color statusColor: "#006979"
    property bool current: false
    property bool disclosure: false
    property bool expanded: false
    Layout.fillWidth: true
    Layout.minimumWidth: 0
    implicitHeight: Math.max(52, contentItem.implicitHeight + topPadding + bottomPadding)
    padding: 12
    hoverEnabled: true
    Accessible.name: text
    Accessible.description: [description, status].filter(Boolean).join(". ")
    Accessible.selected: current
    Accessible.expandable: disclosure
    Accessible.expanded: expanded

    background: Rectangle {
        radius: 9
        color: row.down ? "#cce6eb" : row.current || row.expanded ? "#e3f4f7" : row.hovered ? "#edf6f7" : "white"
        border.width: row.visualFocus ? 3 : 1
        border.color: row.visualFocus || row.current || row.expanded ? "#007c91" : "#c7d3d9"
    }
    contentItem: RowLayout {
        spacing: 10
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 3
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: row.text
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: row.enabled ? "#20353c" : "#52616a"
                font.pixelSize: 16
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                visible: !!text
                text: row.description
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: "#52616a"
                font.pixelSize: 14
            }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                visible: !!text
                text: row.status
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: row.statusColor
                font.pixelSize: 14
                font.bold: true
            }
        }
        Canvas {
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
            rotation: row.disclosure ? (row.expanded ? -90 : 90) : 0
            onPaint: {
                const c = getContext("2d")
                c.reset()
                c.strokeStyle = "#007c91"
                c.lineWidth = 2
                c.lineCap = "round"
                c.lineJoin = "round"
                c.beginPath()
                c.moveTo(6, 3)
                c.lineTo(12, 9)
                c.lineTo(6, 15)
                c.stroke()
            }
        }
    }
}

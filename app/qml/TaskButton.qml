// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
import QtQuick.Controls.Basic as Base
import QtQuick.Layouts

Base.Button {
    id: button
    Layout.fillWidth: true
    Layout.minimumWidth: 0
    property bool destructive: false
    property bool primary: false
    property bool subtle: false
    implicitHeight: Math.max(48, contentItem.implicitHeight + 12)
    leftPadding: 12
    rightPadding: 12
    contentItem: Text {
        text: button.text
        textFormat: Text.PlainText
        color: !button.enabled ? "#67767b" : button.destructive ? "#a12626" : button.primary ? "white" : button.subtle ? "#006875" : "#20353c"
        font: button.font
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        implicitWidth: button.subtle ? 48 : 78
        radius: 8
        color: !button.enabled ? "#eef1f2" : button.primary ? (button.down ? "#005e6a" : "#007383") :
               button.down ? "#d6ecea" : button.subtle ? "transparent" : "white"
        border.color: button.visualFocus ? "#007d83" : button.destructive ? "#a12626" : "#a2b3b9"
        border.width: button.visualFocus ? 2 : button.subtle || button.primary ? 0 : 1
    }
}

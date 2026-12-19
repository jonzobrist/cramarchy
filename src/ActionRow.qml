import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

MenuItem {
    id: actionRow
    property string keys: ""
    horizontalPadding: 11
    verticalPadding: 6
    implicitHeight: visible ? Math.max(33, implicitContentHeight + verticalPadding * 2) : 0
    font.family: ApplicationWindow.window?.font.family || Qt.application.font.family
    font.pixelSize: 14
    arrow: null
    contentItem: RowLayout {
        spacing: 18
        opacity: actionRow.enabled ? 1 : 0.46
        Text {
            Layout.fillWidth: true
            text: actionRow.text
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: theme.foreground
            font: actionRow.font
            renderType: Text.NativeRendering
        }
        Text {
            visible: text.length > 0
            text: actionRow.subMenu ? (actionRow.mirrored ? "‹" : "›") : actionRow.keys
            color: theme.foreground
            opacity: actionRow.highlighted ? 1 : 0.7
            font.family: actionRow.font.family
            renderType: Text.NativeRendering
            font.pixelSize: actionRow.subMenu ? 18 : 12
            font.weight: Font.Medium
        }
    }
    background: Rectangle {
        radius: 8
        antialiasing: true
        color: actionRow.highlighted ? Qt.alpha(theme.accent, theme.light ? 0.14 : 0.18) : "transparent"
    }
}

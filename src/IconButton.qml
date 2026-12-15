import QtQuick
import QtQuick.Controls

ToolButton {
    id: control
    required property string glyph
    required property string hint
    required property color ink
    implicitWidth: 30
    implicitHeight: 30
    padding: 5
    icon.source: "qrc:/icons/" + glyph + ".svg"
    icon.width: 17
    icon.height: 17
    icon.color: ink
    opacity: enabled ? 1 : 0.32
    Accessible.name: hint
    ToolTip.visible: hovered && enabled && !!hint
    ToolTip.delay: 550
    ToolTip.text: hint
    background: Rectangle {
        radius: 7
        color: Qt.alpha(control.ink, control.down ? 0.2 : control.hovered ? 0.11 : 0)
    }
}

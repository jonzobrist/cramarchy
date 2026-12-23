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
    icon.width: 18
    icon.height: 18
    icon.color: theme.cyberpunk && (hovered || visualFocus) ? theme.accent : ink
    opacity: enabled ? 1 : 0.32
    Accessible.name: hint
    SurfaceHint { visible: control.hovered && control.enabled && !!control.hint; text: control.hint }
    background: Rectangle {
        radius: 8
        antialiasing: true
        border.width: control.visualFocus ? 1 : 0
        border.color: control.ink
        color: Qt.alpha(control.ink, control.down ? 0.2 : control.hovered ? 0.11 : 0)
    }
}

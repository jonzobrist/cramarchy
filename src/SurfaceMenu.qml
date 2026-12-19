import QtQuick
import QtQuick.Controls
import QtQuick.Effects

Menu {
    popupType: Popup.Item
    padding: 6
    margins: 8
    overlap: 3
    delegate: ActionRow {}
    background: Rectangle {
        implicitWidth: 320
        radius: 13
        antialiasing: true
        color: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.06))
        border.color: Qt.alpha(theme.foreground, 0.16)
        RectangularShadow {
            anchors.fill: parent
            z: -1
            radius: parent.radius
            blur: 22
            offset: Qt.vector2d(0, 6)
            color: "#48000000"
        }
    }
}

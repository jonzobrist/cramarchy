import QtQuick
import QtQuick.Effects

Rectangle {
    property color tone: theme.accent
    radius: 13
    antialiasing: true
    color: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.055))
    border.color: Qt.alpha(tone, theme.cyberpunk ? 0.58 : 0.36)
    RectangularShadow {
        anchors.fill: parent
        z: -1
        radius: parent.radius
        blur: 22
        offset: Qt.vector2d(0, 6)
        color: "#48000000"
    }
}

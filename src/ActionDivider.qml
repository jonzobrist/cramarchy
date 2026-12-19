import QtQuick
import QtQuick.Controls

MenuSeparator {
    horizontalPadding: 10
    verticalPadding: 5
    contentItem: Rectangle {
        implicitHeight: 1
        color: Qt.alpha(theme.foreground, 0.13)
    }
}

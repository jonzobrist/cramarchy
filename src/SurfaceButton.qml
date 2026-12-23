import QtQuick
import QtQuick.Controls

Button {
    id: button
    horizontalPadding: 13
    verticalPadding: 7
    font.weight: Font.DemiBold
    contentItem: Text {
        text: button.text
        font: button.font
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        color: theme.foreground
        opacity: button.enabled ? 1 : 0.45
    }
    background: Rectangle {
        radius: 8
        color: Qt.alpha(theme.accent, button.down ? 0.30 : button.hovered || button.activeFocus ? 0.19 : 0.09)
        border.color: button.activeFocus ? theme.accent : Qt.alpha(theme.foreground, 0.22)
        border.width: button.activeFocus ? 2 : 1
    }
}

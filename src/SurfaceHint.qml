import QtQuick
import QtQuick.Controls

ToolTip {
    id: hint
    delay: 550
    padding: 9
    margins: 6
    width: Math.min(340, implicitWidth, (Overlay.overlay?.width ?? 352) - 12)
    contentItem: Text {
        text: hint.text
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: theme.foreground
        font.pixelSize: 13
    }
    background: SurfaceFrame { radius: 8 }
}

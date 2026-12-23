import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: notice
    property string message: ""
    property bool failure: false
    property var callback: null
    property string actionLabel: ""
    function post(text, failed = false, label = "", action = null) {
        message = text
        failure = failed
        actionLabel = label
        callback = action
        open()
        expiry.restart()
        if (hover.hovered) expiry.stop()
        body.Accessible.announce(text, Accessible.Polite)
    }
    parent: Overlay.overlay
    focus: false
    modal: false
    closePolicy: Popup.NoAutoClose
    margins: 9
    x: Math.max(9, (parent?.width ?? 0) - width - 12)
    y: 56
    width: Math.min(implicitWidth, (parent?.width ?? 440) - 18)
    padding: 12
    verticalPadding: 8
    transformOrigin: Popup.Top
    enter: Transition {
        NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: 240; easing.type: Easing.OutBack }
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 100 }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 80 } }
    onClosed: { expiry.stop(); callback = null }
    Timer { id: expiry; interval: 4850; onTriggered: notice.close() }
    background: SurfaceFrame {
        id: frame
        tone: notice.failure ? (theme.light ? "#ad213d" : "#ff829a") : (theme.light ? "#087454" : "#63ebbd")
    }
    contentItem: RowLayout {
        spacing: 9
        HoverHandler {
            id: hover
            onHoveredChanged: hovered ? expiry.stop() : expiry.restart()
        }
        Label {
            text: notice.failure ? "!" : "✓"
            font.bold: true
            font.pixelSize: 17
            color: frame.tone
            Accessible.ignored: true
        }
        Label {
            id: body
            Layout.fillWidth: true
            Layout.maximumWidth: 340
            text: notice.message
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: theme.foreground
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
        SurfaceButton {
            visible: !!notice.callback
            text: notice.actionLabel
            focusPolicy: Qt.NoFocus
            onClicked: {
                const action = notice.callback
                notice.close()
                if (action) action()
            }
        }
        IconButton {
            glyph: "close"
            ink: theme.foreground
            hint: qsTr("Dismiss")
            focusPolicy: Qt.NoFocus
            onClicked: notice.close()
        }
    }
}

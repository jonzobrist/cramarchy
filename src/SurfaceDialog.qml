import QtQuick
import QtQuick.Controls

Dialog {
    id: panel
    property string actionLabel: ""
    property string cancelLabel: qsTr("Cancel")
    property var safeButton: null
    modal: true
    focus: true
    padding: 16
    margins: 12
    closePolicy: Popup.CloseOnEscape
    background: SurfaceFrame {}
    footer: DialogButtonBox {
        visible: count > 0
        padding: 12
        topPadding: 0
        spacing: 8
        background: Item {}
        delegate: SurfaceButton {}
    }
    Overlay.modal: Rectangle { color: "#70050914" }
    header: Label {
        visible: !!panel.title
        text: panel.title
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: theme.foreground
        padding: 16
        bottomPadding: 2
        font.pixelSize: 17
        font.weight: Font.DemiBold
    }
    onOpened: {
        if (safeButton) safeButton.forceActiveFocus(Qt.TabFocusReason)
        if (!actionLabel) return
        const accept = standardButton(Dialog.Yes) || standardButton(Dialog.Ok)
        const cancel = standardButton(Dialog.No) || standardButton(Dialog.Cancel)
        if (accept) accept.text = actionLabel
        if (cancel) {
            cancel.text = cancelLabel
            cancel.forceActiveFocus(Qt.TabFocusReason)
        }
    }
}

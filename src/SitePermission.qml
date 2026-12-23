import QtQuick
import QtQuick.Controls
import QtWebEngine

SurfaceDialog {
    id: prompt
    objectName: "permissionPrompt"
    anchors.centerIn: Overlay.overlay
    width: Math.min(420, (Overlay.overlay?.width || 460) - 40)
    title: qsTr("Site permission")
    modal: true
    focus: true
    property var pending: null
    property string capability

    signal mediaGranted()
    function cancel() {
        decide(false)
        close()
    }
    function ask(request) {
        if (pending || !parent.visible) {
            request.deny()
            return
        }
        switch (request.permissionType) {
        case WebEnginePermission.PermissionType.MediaAudioCapture: capability = qsTr("your microphone"); break
        case WebEnginePermission.PermissionType.MediaVideoCapture: capability = qsTr("your camera"); break
        case WebEnginePermission.PermissionType.MediaAudioVideoCapture: capability = qsTr("your camera and microphone"); break
        case WebEnginePermission.PermissionType.Geolocation: capability = qsTr("your location"); break
        case WebEnginePermission.PermissionType.Notifications: capability = qsTr("desktop notifications"); break
        case WebEnginePermission.PermissionType.ClipboardReadWrite: capability = qsTr("your clipboard"); break
        case WebEnginePermission.PermissionType.MouseLock: capability = qsTr("pointer lock"); break
        case WebEnginePermission.PermissionType.LocalFontsAccess: capability = qsTr("local fonts"); break
        default: request.deny(); return
        }
        pending = request
        open()
    }
    function decide(allowed) {
        const request = pending
        pending = null
        if (!request || !request.isValid) return
        if (allowed) {
            if ([WebEnginePermission.PermissionType.MediaAudioCapture,
                 WebEnginePermission.PermissionType.MediaVideoCapture,
                 WebEnginePermission.PermissionType.MediaAudioVideoCapture].includes(request.permissionType))
                mediaGranted()
            request.grant()
        }
        else request.deny()
    }
    onAccepted: decide(true)
    onRejected: decide(false)
    onClosed: if (pending) decide(false)
    contentItem: Label {
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        text: prompt.pending ? qsTr("Allow %1 to access %2?").arg(prompt.pending.origin).arg(prompt.capability) : ""
    }
    safeButton: blockButton
    footer: DialogButtonBox {
        background: Item {}
        padding: 12
        SurfaceButton { id: blockButton; text: qsTr("Block"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
        SurfaceButton { text: qsTr("Allow"); DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
    }
}

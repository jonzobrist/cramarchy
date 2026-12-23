import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SurfaceDialog {
    id: dialog
    required property var browser
    anchors.centerIn: parent
    width: Math.min(490, parent.width - 32)
    title: qsTr("Links from other apps")
    modal: true
    standardButtons: Dialog.Save | Dialog.Cancel
    onOpened: {
        domains.text = (browser.routes[browser.space] || []).join(", ")
        quick.checked = browser.quickLinks
        expire.currentIndex = Math.max(0, durations.indexOf(browser.littleMinutes))
    }
    readonly property var durations: [0, 5, 15, 60, 720]
    readonly property var hosts: domains.text.split(/[,\s]+/).filter(Boolean).map(h => session.routeHost(h))
    readonly property bool valid: hosts.every(h => !!h)
    Binding { target: dialog.standardButton(Dialog.Save); property: "enabled"; value: dialog.valid }
    contentItem: ColumnLayout {
        spacing: 12
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: qsTr("Always open these exact hosts in %1. This replaces any earlier rule for each host.").arg(dialog.browser.spaces[dialog.browser.space])
        }
        TextField {
            id: domains
            Layout.fillWidth: true
            placeholderText: "example.org, work.example.org"
        }
        Label { visible: !dialog.valid; text: qsTr("Enter host names without paths or ports.") }
        CheckBox { id: quick; text: qsTr("Other external links open in Little Windows") }
        Label { text: qsTr("Archive inactive Little Windows after") }
        ComboBox {
            id: expire
            Layout.fillWidth: true
            model: [qsTr("Never"), qsTr("5 minutes"), qsTr("15 minutes"), qsTr("1 hour"), qsTr("12 hours")]
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Automatic archiving closes the window and keeps the address. Unsaved changes will be lost.")
        }
    }
    onAccepted: {
        if (!valid) return
        browser.setRoutes(browser.space, hosts)
        browser.quickLinks = quick.checked
        browser.littleMinutes = durations[expire.currentIndex]
        browser.save()
    }
}

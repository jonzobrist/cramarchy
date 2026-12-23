import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SurfaceDialog {
    id: dialog
    required property var browser
    anchors.centerIn: parent
    modal: true
    focus: true
    width: Math.min(480, parent.width - 32)
    title: qsTr("Space settings")
    standardButtons: Dialog.Save | Dialog.Cancel
    onOpened: {
        accounts.currentIndex = browser.profileId
        engine.currentIndex = (browser.engines[browser.space] ?? -1) + 1
        paletteChoice.currentIndex = browser.palettes[browser.space] || 0
        newName.clear()
        rename.checked = false
    }
    readonly property bool adding: accounts.currentIndex === browser.profiles.length
    readonly property bool switching: accounts.currentIndex !== browser.profileId
    readonly property string proposed: newName.text.trim()
    readonly property bool valid: !(adding || rename.checked) ||
        (!!proposed && (!browser.profiles.includes(proposed) || (!adding && proposed === browser.profiles[accounts.currentIndex])))
    Binding { target: dialog.standardButton(Dialog.Save); property: "enabled"; value: dialog.valid }
    contentItem: ColumnLayout {
        spacing: 10
        Label { text: qsTr("Browser profile") }
        RowLayout {
            ComboBox {
                id: accounts
                Layout.fillWidth: true
                model: dialog.browser.profiles.concat([qsTr("Create a profile…")])
                onActivated: { rename.checked = false; newName.clear() }
            }
            CheckBox {
                id: rename
                visible: !dialog.adding
                text: qsTr("Rename")
                onToggled: newName.text = checked ? accounts.currentText : ""
            }
        }
        TextField {
            id: newName
            visible: dialog.adding || rename.checked
            placeholderText: qsTr("Unique profile name")
            maximumLength: 80
            Layout.fillWidth: true
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: dialog.switching ? qsTr("Saving changes the sign-ins for this space. Open pages reload and unsaved edits will be lost.")
                                   : qsTr("Spaces using the same profile share sign-ins. The second pane has its own profile.")
        }
        Label { text: qsTr("Search engine") }
        ComboBox {
            id: engine
            model: [qsTr("Browser default"), "DuckDuckGo", "Google", "Brave"]
            Layout.fillWidth: true
        }
        Label { text: qsTr("Space colors") }
        ComboBox {
            id: paletteChoice
            Layout.fillWidth: true
            model: dialog.browser.colors.map(p => p[0])
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 24
            radius: 6
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: dialog.browser.colors[paletteChoice.currentIndex]?.[1] || "white" }
                GradientStop { position: 1; color: dialog.browser.colors[paletteChoice.currentIndex]?.[3] || "white" }
            }
        }
        Label { visible: dialog.browser.desktopColors; text: qsTr("Choose Space gradients in Settings to show space colors.") }
    }
    onAccepted: {
        if (!valid) return
        const index = accounts.currentIndex
        const space = browser.space
        const change = {
            engines: browser.replaceAt(browser.engines, space, engine.currentIndex - 1),
            palettes: browser.replaceAt(browser.palettes, space, paletteChoice.currentIndex)
        }
        if (adding) {
            change.profiles = browser.profiles.concat([proposed])
            change.profileKeys = browser.profileKeys.concat([session.newIdentity()])
        } else if (rename.checked) {
            change.profiles = browser.replaceAt(browser.profiles, index, proposed)
        }
        browser.assignProfile(space, index, change)
    }
}

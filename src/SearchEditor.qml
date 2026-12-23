import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SurfaceDialog {
    id: editor
    required property var browser
    anchors.centerIn: parent
    width: Math.min(540, parent.width - 32)
    title: qsTr("Site search shortcuts")
    modal: true
    standardButtons: Dialog.Save | Dialog.Cancel
    property var parsed: session.parseProviders(lines.text)
    onOpened: {
        lines.text = browser.providers
        chat.checked = browser.chatSearch
    }
    Binding { target: editor.standardButton(Dialog.Save); property: "enabled"; value: !editor.parsed.error }
    contentItem: ColumnLayout {
        spacing: 10
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("In Ctrl+T, type a site such as youtube or github and press Tab. Add your own shortcuts below, one per line. Use {searchTerms} for the query.")
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 145
            TextArea {
                id: lines
                placeholderText: "gh https://github.com/search?q={searchTerms}"
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
            }
        }
        Label { visible: !!editor.parsed.error; text: qsTr("Check the keyword and web address on line %1.").arg(editor.parsed.error || 0) }
        CheckBox { id: chat; text: qsTr("Include ChatGPT in site searches") }
    }
    onAccepted: {
        if (parsed.error) return
        browser.providers = lines.text
        browser.chatSearch = chat.checked
        browser.save()
    }
}

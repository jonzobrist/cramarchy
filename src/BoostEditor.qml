import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SurfaceDialog {
    id: editor
    required property var browser
    property string origin
    property string key
    anchors.centerIn: parent
    width: Math.min(490, parent.width - 38)
    height: Math.min(570, parent.height - 34)
    title: qsTr("Boost this site")
    modal: true
    focus: true
    standardButtons: Dialog.Save | Dialog.Cancel
    function edit(pane) {
        origin = session.webOrigin(pane.view.url)
        if (!origin) return
        key = pane.paneProfile.storageName + "|" + origin
        const config = browser.boosts[key] || {}
        inverted.checked = !!config.dark
        contrast.value = config.contrast || 100
        hue.value = config.hue || 0
        family.currentIndex = config.font || 0
        letterCase.currentIndex = config.letterCase || 0
        size.value = config.size || 100
        selectors.text = config.hide || ""
        custom.text = config.css || ""
        open()
    }
    onAccepted: browser.storeBoost(key, {
        dark: inverted.checked, contrast: contrast.value, hue: hue.value, font: family.currentIndex,
        letterCase: letterCase.currentIndex, size: size.value, hide: selectors.text.trim(), css: custom.text.trim()
    })
    contentItem: ScrollView {
        id: scroll
        contentWidth: availableWidth
        clip: true
        ColumnLayout {
            width: scroll.availableWidth
            spacing: 10
            Label {
                text: editor.origin
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                Layout.fillWidth: true
                font.bold: true
            }
            CheckBox { id: inverted; text: qsTr("Invert page colors for dark reading") }
            GridLayout {
                columns: 2
                Layout.fillWidth: true
                Label { text: qsTr("Hue  %1°").arg(hue.value) }
                Slider { id: hue; from: 0; to: 360; stepSize: 1; Layout.fillWidth: true }
                Label { text: qsTr("Contrast  %1%").arg(contrast.value) }
                Slider { id: contrast; from: 50; to: 180; stepSize: 1; Layout.fillWidth: true }
                Label { text: qsTr("Text size  %1%").arg(size.value) }
                Slider { id: size; from: 70; to: 180; stepSize: 5; Layout.fillWidth: true }
                Label { text: qsTr("Typeface") }
                ComboBox { id: family; model: ["Original", "Sans serif", "Serif", "Monospace"]; Layout.fillWidth: true }
                Label { text: qsTr("Letter case") }
                ComboBox { id: letterCase; model: ["Original", "Uppercase", "Lowercase", "Capitalize"]; Layout.fillWidth: true }
            }
            Label { text: qsTr("Hide elements by CSS selector") }
            TextField { id: selectors; placeholderText: ".banner, #newsletter"; Layout.fillWidth: true }
            Label { text: qsTr("Custom CSS · only use styles you trust") }
            TextArea {
                id: custom
                Layout.fillWidth: true
                Layout.minimumHeight: 82
                wrapMode: TextEdit.Wrap
                font.family: "monospace"
                placeholderText: "article { max-width: 68ch; }"
            }
            Button {
                text: qsTr("Remove Boost")
                enabled: !!editor.browser.boosts[editor.key]
                onClicked: { editor.browser.storeBoost(editor.key, null); editor.close() }
            }
        }
    }
}

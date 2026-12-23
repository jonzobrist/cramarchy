import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

SurfaceDialog {
    id: library
    required property string profileKey
    required property var history
    required property var archive
    signal visit(string url)
    signal restore(int tabId)
    signal clearHistory()
    signal clearArchive()
    anchors.centerIn: parent
    width: Math.min(610, parent.width - 40)
    modal: true
    focus: true
    standardButtons: Dialog.Close
    function confirmClear() {
        confirm.section = sections.currentIndex
        confirm.owner = profileKey
        confirm.open()
    }
    function showSection(index) {
        filter.clear()
        sections.currentIndex = index
        open()
        filter.forceActiveFocus()
    }
    contentItem: ColumnLayout {
        TabBar {
            id: sections
            Layout.fillWidth: true
            TabButton { text: qsTr("History") }
            TabButton { text: qsTr("Archive") }
        }
        TextField {
            id: filter
            Layout.fillWidth: true
            placeholderText: qsTr("Search titles and addresses")
            onAccepted: if (items.currentItem) items.currentItem.clicked()
            Keys.onDownPressed: items.forceActiveFocus()
        }
        ListView {
            id: items
            Layout.fillWidth: true
            implicitHeight: Math.min(390, library.parent.height * 0.48)
            clip: true
            model: (sections.currentIndex === 0 ? library.history : library.archive)
                .filter(item => (item.title + " " + item.url).toLowerCase().includes(filter.text.toLowerCase()))
            onModelChanged: currentIndex = 0
            Keys.onReturnPressed: if (currentItem) currentItem.clicked()
            ScrollBar.vertical: ScrollBar {}
            Label {
                anchors.centerIn: parent
                visible: !items.count
                text: qsTr("No matching pages")
            }
            delegate: ItemDelegate {
                required property var modelData
                width: items.width
                highlighted: ListView.isCurrentItem
                contentItem: Column {
                    Label {
                        width: parent.width
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        text: modelData.title || modelData.url
                    }
                    Label {
                        width: parent.width
                        opacity: 0.7
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        text: modelData.url
                    }
                }
                onClicked: {
                    library.close()
                    if (sections.currentIndex === 0) library.visit(modelData.url)
                    else library.restore(modelData.id)
                }
            }
        }
        Button {
            text: sections.currentIndex === 0 ? qsTr("Clear history…") : qsTr("Clear archive…")
            visible: sections.currentIndex === 0 ? library.history.length > 0 : library.archive.length > 0
            onClicked: library.confirmClear()
        }
    }
    SurfaceDialog {
        id: confirm
        actionLabel: qsTr("Clear")
        objectName: "confirmLibraryClear"
        property int section
        property string owner
        anchors.centerIn: Overlay.overlay
        title: section === 0 ? qsTr("Clear history for this profile?") : qsTr("Clear the archive across all spaces?")
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: {
            // A shortcut or external command can change the target while open.
            if (section !== sections.currentIndex || !library.visible) return
            if (section === 1) library.clearArchive()
            else if (owner && owner === library.profileKey) library.clearHistory()
        }
    }
}

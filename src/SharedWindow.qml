import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: shell
    required property var browser
    property var page: null
    property bool sidebar: true
    property int revision: 0
    readonly property int selectedId: page?.tabId ?? -1
    title: qsTr("Cramarchy · Shared tabs")
    transientParent: null
    width: 990
    height: 700
    minimumWidth: 540
    minimumHeight: 320
    color: theme.background
    font: browser.font
    palette: browser.palette
    function detach() {
        if (!page) return
        const previous = page
        page = null
        previous.companion = null
        previous.parent = browser.pageContainer
    }
    function choose(t) {
        if (!t || browser.tabById.get(t.id) !== t) return false
        const owner = browser.pages[t.id]?.companion
        if (t.id === browser.selectedId || t.id === browser.paired?.tabId || owner) {
            const target = owner || browser
            target.raise()
            target.requestActivate()
            browser.pages[t.id]?.focusPage()
            return false
        }
        const next = browser.livePage(t)
        if (!next) return false
        detach()
        page = next
        next.parent = canvas
        next.companion = shell
        next.focusPage()
        return true
    }
    onClosing: {
        detach()
        browser.companions = browser.companions.filter(w => w !== shell)
        destroy()
    }
    Shortcut { sequence: "Ctrl+T"; onActivated: shell.browser.newSharedTab(shell) }
    Shortcut { sequence: "Ctrl+S"; onActivated: shell.sidebar = !shell.sidebar }
    Shortcut { sequence: "Ctrl+L"; onActivated: shell.page?.editAddress() }
    Shortcut { sequence: "Ctrl+W"; onActivated: shell.close() }
    Shortcut { sequence: "Ctrl+N"; onActivated: shell.browser.openShared() }
    RowLayout {
        anchors.fill: parent
        anchors.margins: 8
        ListView {
            id: list
            visible: shell.sidebar
            Layout.preferredWidth: 210
            Layout.fillHeight: true
            clip: true
            model: shell.browser.tabs
            spacing: 3
            header: SurfaceButton {
                text: qsTr("+ New tab")
                width: list.width
                onClicked: shell.browser.newSharedTab(shell)
            }
            delegate: ItemDelegate {
                required property var modelData
                width: list.width
                highlighted: shell.selectedId === modelData.id
                onClicked: shell.choose(modelData)
                background: Rectangle {
                    radius: 8
                    color: Qt.alpha(theme.accent, parent.highlighted ? 0.23 : parent.hovered ? 0.1 : 0)
                }
                contentItem: Column {
                    Label {
                        width: parent.width
                        text: shell.browser.spaces[modelData.space] + (modelData.folder ? " / " + modelData.folder : "")
                        textFormat: Text.PlainText
                        color: theme.foreground
                        opacity: 0.7
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                    Label {
                        width: parent.width
                        text: { shell.revision; return shell.browser.caption(modelData) }
                        textFormat: Text.PlainText
                        color: theme.foreground
                        elide: Text.ElideRight
                    }
                }
            }
        }
        Item {
            id: canvas
            Layout.fillWidth: true
            Layout.fillHeight: true
            Label {
                anchors.centerIn: parent
                visible: !shell.page
                text: qsTr("Select a tab from the sidebar")
                color: theme.foreground
            }
        }
    }
}

import QtQuick
import QtQuick.Controls

SurfaceMenu {
    id: menu
    required property var browser
    ActionRow { text: qsTr("New tab"); keys: "Ctrl+T"; onTriggered: browser.openCommand() }
    ActionRow { text: qsTr("Little Window"); keys: "Ctrl+Alt+N"; onTriggered: browser.littleWindow() }
    ActionRow { text: qsTr("New private window"); keys: "Ctrl+Shift+N"; onTriggered: session.openPrivateWindow() }
    ActionDivider {}
    ActionRow { text: qsTr("Find on page"); keys: "Ctrl+F"; onTriggered: browser.activePane.findInPage() }
    ActionRow { text: qsTr("Reader"); keys: "F9"; onTriggered: browser.readPage() }
    ActionRow {
        text: qsTr("Boost this site…"); keys: "Ctrl+Shift+B"
        enabled: !!session.webOrigin(browser.activePane?.view.url || "")
        onTriggered: browser.editBoost()
    }
    SurfaceMenu {
        title: qsTr("Copy and export")
        ActionRow { text: qsTr("Copy Markdown link"); keys: "Ctrl+Shift+M"; onTriggered: browser.copyMarkdown() }
        ActionRow { text: qsTr("Copy selection as quote"); keys: "Ctrl+Shift+E"; onTriggered: browser.copyQuote() }
        ActionRow { text: qsTr("Capture region"); keys: "Ctrl+Shift+X"; onTriggered: browser.captureRegion() }
        ActionDivider {}
        ActionRow { text: qsTr("Save page…"); keys: "Ctrl+Shift+S"; onTriggered: browser.chooseOutput("page") }
        ActionRow { text: qsTr("Print to PDF…"); keys: "Ctrl+P"; onTriggered: browser.chooseOutput("pdf") }
    }
    ActionDivider {}
    ActionRow { text: qsTr("Space settings and profiles…"); onTriggered: browser.editSpace() }
    SurfaceMenu {
        title: qsTr("Browser tools")
        ActionRow { text: qsTr("Site search shortcuts…"); onTriggered: browser.editSearch() }
        ActionRow { text: qsTr("Links from other apps…"); onTriggered: browser.editRoutes() }
        ActionRow { text: qsTr("Downloads folder…"); onTriggered: browser.chooseDownloads() }
        ActionDivider {}
        ActionRow { text: qsTr("Task manager"); keys: "Shift+Esc"; onTriggered: browser.showTasks() }
        ActionRow { text: qsTr("Developer tools"); keys: "F12"; onTriggered: browser.activePane.toggleTools() }
    }
    ActionRow { text: qsTr("New shared window"); keys: "Ctrl+N"; onTriggered: browser.openShared() }
    ActionRow { text: qsTr("Keyboard shortcuts"); keys: "F1"; onTriggered: browser.showShortcuts() }
    ActionRow { text: qsTr("Settings"); keys: "Ctrl+,"; onTriggered: browser.openSettings() }
}

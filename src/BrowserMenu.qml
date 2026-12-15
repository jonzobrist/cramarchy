import QtQuick
import QtQuick.Controls

Menu {
    id: menu
    required property var browser
    MenuItem { text: qsTr("New tab     Ctrl+T"); onTriggered: browser.openCommand() }
    MenuItem { text: qsTr("Little Window     Ctrl+Alt+N"); onTriggered: browser.littleWindow() }
    MenuItem { text: qsTr("New private window"); onTriggered: session.openPrivateWindow() }
    MenuItem { text: qsTr("Space settings and profiles…"); onTriggered: browser.editSpace() }
    MenuItem { text: qsTr("Site search shortcuts…"); onTriggered: browser.editSearch() }
    MenuItem { text: qsTr("Links from other apps…"); onTriggered: browser.editRoutes() }
    MenuSeparator {}
    MenuItem {
        text: qsTr("Boost this site…")
        enabled: !!session.webOrigin(browser.activePane?.view.url || "")
        onTriggered: browser.editBoost()
    }
    MenuItem { text: qsTr("Reader     F9"); onTriggered: browser.readPage() }
    MenuItem { text: qsTr("Capture region"); onTriggered: browser.captureRegion() }
    MenuItem { text: qsTr("Find on page     Ctrl+F"); onTriggered: browser.activePane.findInPage() }
    MenuItem { text: qsTr("Copy Markdown link"); onTriggered: browser.copyMarkdown() }
    MenuItem { text: qsTr("Copy selected text as quote"); onTriggered: browser.copyQuote() }
    MenuItem { text: qsTr("Save page…"); onTriggered: browser.chooseOutput("page") }
    MenuItem { text: qsTr("Print to PDF…"); onTriggered: browser.chooseOutput("pdf") }
    MenuItem { text: qsTr("Downloads folder…"); onTriggered: browser.chooseDownloads() }
    MenuSeparator {}
    MenuItem { text: qsTr("Task manager     Shift+Esc"); onTriggered: browser.showTasks() }
    MenuItem { text: qsTr("Developer tools     F12"); onTriggered: browser.activePane.toggleTools() }
    MenuItem { text: qsTr("Keyboard shortcuts     F1"); onTriggered: browser.showShortcuts() }
    MenuItem { text: qsTr("Settings     Ctrl+,"); onTriggered: browser.openSettings() }
}

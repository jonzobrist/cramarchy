import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine

ApplicationWindow {
    id: little
    font: browser.font
    required property var browser
    required property var account
    required property string address
    required property int engine
    property alias view: web
    property int archiveMinutes: 0
    width: 760
    height: 590
    minimumWidth: 430
    minimumHeight: 310
    title: (web.title || qsTr("Little Window")) + " · Cramarchy"
    color: theme.background
    palette.text: theme.foreground
    palette.windowText: theme.foreground
    palette.base: theme.background
    Component.onCompleted: {
        show()
        requestActivate()
        if (address === "about:blank") field.forceActiveFocus()
    }
    function promote(index) {
        const url = browser.safeUrl(web.url.toString())
        if (url === "about:blank" || !browser.spaces[index]) return
        browser.openInSpace(url, index)
        close()
        browser.show()
        browser.requestActivate()
    }
    onClosing: browser.forgetLittle(little)
    Timer {
        interval: Math.max(1, little.archiveMinutes) * 60000
        running: !little.active && little.visible && little.archiveMinutes > 0 && !web.recentlyAudible
        onTriggered: {
            little.browser.archiveLittle(web.url.toString(), web.title, target.currentIndex)
            little.close()
        }
    }
    Shortcut { sequence: "Ctrl+W"; onActivated: little.close() }
    Shortcut { sequence: "Ctrl+L"; onActivated: { field.forceActiveFocus(); field.selectAll() } }
    Shortcut { sequence: "Ctrl+R"; onActivated: web.reload() }
    Shortcut { sequence: "Ctrl+Return"; onActivated: little.promote(target.currentIndex) }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 7
        RowLayout {
            Layout.fillWidth: true
            IconButton { glyph: "back"; hint: qsTr("Back"); ink: theme.foreground; enabled: web.canGoBack; onClicked: web.goBack() }
            IconButton { glyph: "forward"; hint: qsTr("Forward"); ink: theme.foreground; enabled: web.canGoForward; onClicked: web.goForward() }
            IconButton { glyph: "reload"; hint: qsTr("Reload"); ink: theme.foreground; onClicked: web.reload() }
            TextField {
                id: field
                Layout.fillWidth: true
                placeholderText: qsTr("Search or enter address")
                selectByMouse: true
                onAccepted: {
                    const targetUrl = session.destination(text, little.engine)
                    if (targetUrl) { web.url = targetUrl; web.forceActiveFocus() }
                }
                onActiveFocusChanged: if (!activeFocus) text = session.displayUrl(web.url)
            }
            ComboBox {
                id: target
                model: little.browser.spaces
                Layout.preferredWidth: Math.min(155, little.width * 0.23)
                Component.onCompleted: currentIndex = little.browser.space
            }
            Button {
                text: qsTr("Open in tab")
                enabled: !!session.webOrigin(web.url)
                onClicked: little.promote(target.currentIndex)
            }
        }
        WebEngineView {
            id: web
            profile: little.account
            url: little.address
            Layout.fillWidth: true
            Layout.fillHeight: true
            onUrlChanged: if (!field.activeFocus) field.text = session.displayUrl(url)
            onWindowCloseRequested: little.close()
            onNewWindowRequested: request => {
                if (request.userInitiated && session.webOrigin(request.requestedUrl))
                    web.url = request.requestedUrl
            }
            onPermissionRequested: request => permission.ask(request)
        }
    }
    SitePermission { id: permission }
}

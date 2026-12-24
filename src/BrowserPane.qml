import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine
import "Boost.js" as Boost

ColumnLayout {
    id: pane
    required property WebEngineProfile paneProfile
    required property bool selected
    required property int searchEngine
    signal pdfFinished(string path, bool ok)
    signal activated()
    signal pageVisited(string address, string pageTitle)
    signal fullscreenChangedByPage(bool enabled)
    property var boosts: ({})
    property string styledOrigin: ""
    function applyBoost() {
        const origin = session.webOrigin(page.url)
        const config = boosts[paneProfile.storageName + "|" + origin]
        if (origin && (config || styledOrigin === origin))
            page.runJavaScript(Boost.script(origin, config), 1)
        styledOrigin = config ? origin : ""
    }
    onBoostsChanged: if (page && paneProfile) applyBoost()
    property string ownerSpaceKey: ""
    property int generation: 0
    property bool rendererLost: false
    property var closeDone: null
    property bool cancelledClose: false
    property bool captureRequested: false
    property bool formNavigation: false
    readonly property bool sleepProtected: rendererLost || !!closeDone || inspector.active || !!permission.pending || captureRequested || formNavigation
    function toggleTools() {
        inspector.active = !inspector.active
    }
    function zoom(step) {
        page.zoomFactor = session.nextZoom(page.zoomFactor, step)
    }
    property var opensInToday: target => false
    signal newTodayTab(string target)
    function submitAddress(text) {
        const target = session.destination(text, searchEngine)
        if (!target) return
        if (opensInToday(target)) {
            focusPage()
            newTodayTab(target)
        } else navigate(target)
    }
    function acceptsReply(token, address) {
        return token === generation && visible && selected && !rendererLost &&
               address === page.url.toString()
    }
    function readSelection(callback) {
        const token = generation
        const url = page.url.toString()
        page.runJavaScript("String(window.getSelection())", 1, selection => {
            if (pane && pane.acceptsReply(token, url)) callback(selection)
        })
    }
    function findSelection() {
        readSelection(selection => {
            search.text = selection || ""
            findInPage()
        })
    }
    function findInPage() {
        finder.visible = true
        search.forceActiveFocus()
        search.selectAll()
        page.findText(search.text)
    }
    function dismissFind() {
        page.findText("")
        finder.visible = false
        focusPage()
    }
    signal openLink(var request)
    signal closeRequested()
    function finishClose(reason) {
        const done = closeDone
        closeDone = null
        if (done) {
            cancelledClose = true
            done(reason)
        }
    }
    function cancelOperations(reason = "cancelled") {
        ++generation
        if (permission.pending) permission.cancel()
        finishClose(reason)
        if (leave.request) leave.reject()
    }
    function askToClose(done) {
        closeDone = done
        cancelledClose = false
        if (rendererLost) finishClose("accepted")
        else page.triggerWebAction(WebEngineView.RequestClose)
    }
    function exitFullscreen() {
        page.triggerWebAction(WebEngineView.ExitFullScreen)
    }
    property alias view: page
    readonly property bool editingAddress: address.activeFocus
    function navigate(target) {
        page.url = target
        focusPage()
    }
    spacing: 0

    function editAddress() {
        activated()
        address.forceActiveFocus()
        if (page.url.toString() === "about:blank") address.clear()
        address.selectAll()
    }

    function focusPage() {
        activated()
        page.forceActiveFocus()
    }


    signal toggleSidebar()
    signal toggleSplit()
    property bool desktopColors: false
    property bool allowSplit: true
    property bool splitMode: false
    property color toolbarColor: "#414ed5"
    readonly property color barColor: desktopColors ? theme.background : toolbarColor
    readonly property color ink: desktopColors ? theme.foreground : "white"

    Rectangle {
        visible: !page.isFullScreen
        Layout.fillWidth: true
        implicitHeight: 38
        topLeftRadius: 10
        topRightRadius: 10
        antialiasing: true
        color: theme.cyberpunk ? Qt.tint(pane.barColor, Qt.alpha(theme.foreground, 0.055)) : pane.barColor
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            spacing: 2
            IconButton { glyph: "sidebar"; ink: pane.ink; hint: qsTr("Toggle sidebar  Ctrl+S"); onClicked: pane.toggleSidebar() }
            IconButton {
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: historyMenu.showHistory(true)
                }
                glyph: "back"; ink: pane.ink; hint: qsTr("Back"); enabled: page.canGoBack
                onClicked: { page.goBack(); pane.focusPage() }
            }
            IconButton {
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: historyMenu.showHistory(false)
                }
                glyph: "forward"; ink: pane.ink; hint: qsTr("Forward"); enabled: page.canGoForward
                onClicked: { page.goForward(); pane.focusPage() }
            }
            IconButton {
                glyph: page.loading ? "close" : "reload"; ink: pane.ink
                hint: page.loading ? qsTr("Stop") : qsTr("Reload")
                onClicked: page.loading ? page.stop() : page.reload()
            }
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Row {
                    anchors.centerIn: parent
                    z: 1
                    visible: !address.activeFocus
                    spacing: 6
                    IconButton {
                        visible: parent.parent.width > 150 && !!site.text
                        glyph: "link"; ink: pane.ink; hint: qsTr("Copy clean URL  Ctrl+Shift+C")
                        enabled: !!site.text
                        onClicked: session.copyCleanUrl(page.url)
                    }
                    Text {
                        id: site
                        height: 30
                        verticalAlignment: Text.AlignVCenter
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        color: pane.ink
                        text: session.siteName(page.url)
                        textFormat: Text.PlainText
                        width: Math.max(0, Math.min(implicitWidth, parent.parent.width - 40))
                        elide: Text.ElideMiddle
                    }
                }
                TextField {
                    id: address
                    objectName: "address"
                    anchors.fill: parent
                    anchors.margins: 2
                    color: activeFocus ? pane.ink : "transparent"
                    placeholderTextColor: Qt.alpha(pane.ink, 0.78)
                    placeholderText: qsTr("Search or enter address")
                    horizontalAlignment: activeFocus ? Text.AlignLeft : Text.AlignHCenter
                    leftPadding: 8
                    font.pixelSize: 13
                    background: Rectangle {
                        color: address.activeFocus ? Qt.alpha(pane.ink, 0.16) : "transparent"
                        radius: 7
                    }
                    Accessible.name: placeholderText
                    selectByMouse: true
                    onActiveFocusChanged: {
                        if (activeFocus) { pane.activated(); selectAll() }
                        else text = session.displayUrl(page.url)
                    }
                    onAccepted: pane.submitAddress(text)
                    Keys.onEscapePressed: pane.focusPage()
                }
            }
            ToolButton {
                visible: Math.abs(page.zoomFactor - 1) > 0.001
                text: Math.round(page.zoomFactor * 100) + "%"
                palette.buttonText: pane.ink
                onClicked: page.zoomFactor = 1
            }
            IconButton {
                visible: pane.allowSplit
                glyph: "split"; ink: pane.ink
                hint: pane.splitMode ? qsTr("Close split") : qsTr("Split view")
                onClicked: pane.toggleSplit()
            }
        }
    }
    RowLayout {
        id: finder
        visible: false
        Layout.fillWidth: true
        Layout.margins: 5
        TextField {
            id: search
            objectName: "findField"
            Layout.fillWidth: true
            placeholderText: qsTr("Find in page")
            onTextEdited: page.findText(text)
            onAccepted: page.findText(text)
            Keys.onEscapePressed: pane.dismissFind()
        }
        Label { id: matches; objectName: "matchCount" }
        ToolButton { text: "↑"; Accessible.name: qsTr("Previous match"); onClicked: page.findText(search.text, WebEngineView.FindBackward) }
        ToolButton { text: "↓"; Accessible.name: qsTr("Next match"); onClicked: page.findText(search.text) }
        ToolButton { text: "×"; Accessible.name: qsTr("Close find"); onClicked: pane.dismissFind() }
    }
    Rectangle {
        Layout.fillWidth: true
        visible: pane.splitMode && !page.isFullScreen
        implicitHeight: 2
        color: pane.selected ? theme.accent : theme.background
    }
    SurfaceMenu {
        id: historyMenu
        property bool back: true
        function showHistory(previous) {
            back = previous
            popup()
        }
        Instantiator {
            active: historyMenu.visible
            model: historyMenu.back ? page.history.backItems : page.history.forwardItems
            delegate: ActionRow {
                required property string title
                required property url url
                required property int offset
                text: title || url.toString()
                onTriggered: page.goBackOrForward(offset)
            }
            onObjectAdded: (index, item) => historyMenu.insertItem(index, item)
            onObjectRemoved: (index, item) => historyMenu.removeItem(item)
        }
    }
    SitePermission {
        id: permission
        onMediaGranted: pane.captureRequested = true
    }
    SurfaceDialog {
        id: leave
        actionLabel: qsTr("Leave")
        cancelLabel: qsTr("Stay")
        objectName: "confirmPageClose"
        width: Math.min(380, (Overlay.overlay?.width || 420) - 40)
        property var request: null
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Leave this page?")
        contentItem: Label { text: qsTr("Unsaved changes may be lost.") }
        standardButtons: Dialog.Yes | Dialog.No
        function resolve(allow) {
            const pending = request
            request = null
            if (!pending) return
            if (allow) pending.dialogAccept()
            else {
                const done = pane.closeDone
                pending.dialogReject()
                // Chromium unwinds beforeunload asynchronously. Keep duplicate
                // close actions coalesced until the renderer responds again.
                if (done) page.runJavaScript("0", 1, () => {
                    if (pane && pane.closeDone === done) pane.finishClose("refused")
                })
            }
        }
        onAccepted: resolve(true)
        onRejected: resolve(false)
    }
    onVisibleChanged: if (!visible) cancelOperations()
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
        WebEngineView {
            id: page
            objectName: "page"
            anchors.fill: parent
            profile: pane.paneProfile
            url: "about:blank"
            backgroundColor: url.toString() === "about:blank" ? theme.background : "white"
            settings.fullScreenSupportEnabled: true
            onFullScreenRequested: request => {
                if (request.toggleOn && !pane.visible) {
                    request.reject()
                    return
                }
                if (request.toggleOn) {
                    finder.visible = false
                    pane.focusPage()
                }
                request.accept()
                pane.fullscreenChangedByPage(request.toggleOn)
            }
            onPdfPrintingFinished: (path, success) => pane.pdfFinished(path, success)
            onLinkHovered: target => destination.text = target.toString()
            onFindTextFinished: result => matches.text = result.activeMatch + " / " + result.numberOfMatches
            onRenderProcessTerminated: (status, code) => {
                pane.rendererLost = status !== WebEngineView.NormalTerminationStatus
                pane.cancelOperations("renderer_lost")
                pane.captureRequested = false
                pane.formNavigation = false
                if (page.isFullScreen) pane.fullscreenChangedByPage(false)
                if (status !== WebEngineView.NormalTerminationStatus)
                    errorLabel.text = qsTr("Page stopped responding. Press Ctrl+R to reload.")
            }
            onActiveFocusChanged: if (activeFocus) pane.activated()
            onPermissionRequested: request => {
                if (!pane.visible || pane.rendererLost) { request.deny(); return }
                permission.ask(request)
            }
            onNavigationRequested: request => {
                if (request.isMainFrame) pane.formNavigation = request.hasFormData
            }
            onJavaScriptDialogRequested: request => {
                if (request.type !== JavaScriptDialogRequest.DialogTypeBeforeUnload || !pane.closeDone) return
                request.accepted = true
                if (!pane.visible || leave.request) {
                    pane.finishClose("refused")
                    request.dialogReject()
                    return
                }
                leave.request = request
                leave.open()
            }
            onWindowCloseRequested: {
                if (pane.closeDone) pane.finishClose("accepted")
                else if (!pane.cancelledClose && !pane.rendererLost) pane.closeRequested()
            }
            onNewWindowRequested: request => {
                if (request.userInitiated) pane.openLink(request)
            }
            onUrlChanged: {
                if (!address.activeFocus) address.text = session.displayUrl(url)
            }
            onLoadingChanged: request => {
                if (request.status === WebEngineView.LoadSucceededStatus) {
                    if (pane.rendererLost || request.url.toString() !== page.url.toString()) return
                    pane.cancelledClose = false
                    page.runJavaScript(`if (globalThis.__craEdited === undefined) {
                        globalThis.__craEdited = false;
                        const changed = () => globalThis.__craEdited = true;
                        addEventListener("input", changed, true);
                        addEventListener("change", changed, true);
                    }`, 1)
                    pane.applyBoost()
                    pane.pageVisited(request.url.toString(), page.title)
                }
                if (request.status === WebEngineView.LoadStartedStatus) {
                    pane.cancelOperations()
                    pane.rendererLost = false
                    pane.captureRequested = false
                }
                if (request.status === WebEngineView.LoadFailedStatus)
                    errorLabel.text = request.errorString
                else if (request.status === WebEngineView.LoadStartedStatus)
                    errorLabel.text = ""
            }
        }
        Label {
            id: destination
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.margins: 6
            z: 1
            visible: !!text
            padding: 6
            width: Math.min(implicitWidth, parent.width - 12)
            elide: Text.ElideRight
            textFormat: Text.PlainText
            color: theme.foreground
            background: Rectangle { color: theme.background; radius: 6 }
        }
        StartPage {
            visible: page.url.toString() === "about:blank" || !page.url.toString()
            anchors.fill: parent
            desktopColors: pane.desktopColors
            searchEngine: pane.searchEngine
            onNavigate: target => pane.navigate(target)
            onActiveFocusChanged: if (activeFocus) pane.activated()
        }
    }
    Loader {
        id: inspector
        objectName: "inspector"
        active: false
        visible: active && !page.isFullScreen
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(100, pane.height * 0.42)
        sourceComponent: WebEngineView {
            profile: pane.paneProfile
            inspectedView: page
        }
    }
    Label {
        id: errorLabel
        visible: text.length > 0
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
}

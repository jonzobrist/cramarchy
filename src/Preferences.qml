import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtWebEngine

SurfaceDialog {
    id: settings
    required property var browser
    anchors.centerIn: parent
    width: Math.min(560, parent.width - 36)
    height: Math.min(450, parent.height - 36)
    title: qsTr("Cramarchy settings")
    background: Rectangle {
        radius: 16
        antialiasing: true
        color: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.045))
        border.color: Qt.alpha(theme.foreground, 0.16)
    }
    modal: true
    focus: true
    padding: 20
    topPadding: 6
    font.family: browser.font.family
    font.pixelSize: 14
    header: RowLayout {
        Label {
            Layout.fillWidth: true
            padding: 20
            bottomPadding: 12
            text: settings.title
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }
        IconButton {
            Layout.rightMargin: 14
            glyph: "close"; ink: theme.foreground; hint: qsTr("Close settings")
            onClicked: settings.reject()
        }
    }
    component SectionTab: TabButton {
        id: tab
        implicitHeight: 36
        contentItem: Text {
            text: tab.text
            font: tab.font
            color: theme.foreground
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            opacity: tab.checked || tab.hovered ? 1 : 0.75
        }
        background: Rectangle {
            radius: 8
            color: tab.checked ? Qt.alpha(theme.accent, 0.16) : Qt.alpha(theme.foreground, tab.hovered ? 0.08 : 0)
            border.color: tab.visualFocus ? theme.accent : "transparent"
        }
    }
    component PreferenceCheck: CheckBox {
        id: check
        spacing: 9
        leftPadding: 0
        implicitHeight: 30
        indicator: Rectangle {
            implicitWidth: 18
            implicitHeight: 18
            x: check.mirrored ? check.width - width : 0
            anchors.verticalCenter: parent.verticalCenter
            radius: 5
            color: check.checked ? theme.accent : Qt.alpha(theme.foreground, 0.05)
            border.color: check.checked || check.visualFocus ? theme.accent : Qt.alpha(theme.foreground, 0.48)
            Text {
                anchors.centerIn: parent
                text: "✓"
                visible: check.checked
                font.bold: true
                color: theme.accentForeground
            }
        }
    }
    component Choice: ComboBox {
        id: choice
        Layout.preferredWidth: 190
        implicitHeight: 34
        leftPadding: 12
        rightPadding: 28
        background: Rectangle {
            radius: 8
            color: Qt.alpha(theme.foreground, choice.hovered ? 0.1 : 0.055)
            border.color: choice.activeFocus ? theme.accent : Qt.alpha(theme.foreground, 0.16)
        }
        indicator: Text {
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: "⌄"
            color: theme.foreground
        }
    }
    property string message: ""
    property var candidates: []
    property var extensions: []
    readonly property var account: browser.left?.paneProfile || leftProfile
    readonly property var manager: account.extensionManager
    property var temporary: ({})
    function refreshExtensions() {
        // Qt also lists built-in WebEngine components, including its PDF viewer.
        const prefix = manager.installPath + "/"
        const local = temporary[account.storageName] || []
        extensions = Array.from(manager.extensions).filter(e =>
            (e.isInstalled && e.path.startsWith(prefix)) || local.includes(e.id))
    }
    onManagerChanged: if (manager) refreshExtensions()

    function showAction(extension) {
        action.url = extension.actionPopupUrl
        popup.open()
    }
    onOpened: {
        refreshExtensions()
        message = ""
    }
    function prepare(rows) {
        const addresses = new Set(browser.tabs.map(t => JSON.stringify([browser.spaces[t.space], t.home || t.url])))
        const additions = []
        for (const row of rows) {
            const key = JSON.stringify([row.spaceName, row.home || row.url])
            if (addresses.has(key)) continue
            addresses.add(key)
            additions.push(row)
        }
        candidates = additions
        if (additions.length) preview.open()
        else message = qsTr("All these pages are already in your sidebar.")
    }
    Connections {
        target: transfer
        function onFailed(reason) { settings.message = reason }
        function onExported() { settings.message = qsTr("Sidebar exported.") }
        function onImported(tabs) { settings.prepare(tabs) }
        function onInstallChosen(path) {
            if (privateMode) return
            confirmInstall.path = path
            confirmInstall.open()
        }
        function onExtensionChosen(path) { settings.manager.loadExtension(path) }
    }
    Connections {
        target: settings.manager
        function onInstallFinished(extension) {
            if (extension.error) { settings.message = extension.error; return }
            settings.refreshExtensions()
            settings.message = qsTr("Installed %1").arg(extension.name)
        }
        function onUninstallFinished(extension) {
            settings.message = extension.error || qsTr("Removed extension")
            settings.refreshExtensions()
        }
        function onLoadFinished(extension) {
            if (extension.isInstalled) { settings.refreshExtensions(); return }
            if (!extension.isLoaded) settings.message = extension.error || qsTr("Could not load extension.")
            else {
                settings.manager.setExtensionEnabled(extension, true)
                const key = settings.account.storageName
                settings.temporary[key] = (settings.temporary[key] || []).concat([extension.id])
                settings.refreshExtensions()
                settings.message = qsTr("Loaded %1 for this session.").arg(extension.name)
            }
        }
        function onUnloadFinished(extension) {
            if (extension.error) settings.message = extension.error
            else {
                const key = settings.account.storageName
                settings.temporary[key] = (settings.temporary[key] || []).filter(id => id !== extension.id)
                settings.refreshExtensions()
                settings.message = qsTr("Extension unloaded.")
            }
        }
    }
    SurfaceDialog {
        id: confirmInstall
        actionLabel: qsTr("Install")
        width: 420
        property string path
        anchors.centerIn: Overlay.overlay
        title: qsTr("Install this extension?")
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        Label {
            width: 380
            wrapMode: Text.WrapAnywhere
            textFormat: Text.PlainText
            text: qsTr("Only install trusted code. This extension can read and change pages in profile %1 and run on future launches.\n\n%2")
                       .arg(settings.browser.profiles[settings.browser.profileId]).arg(confirmInstall.path)
        }
        onAccepted: settings.manager.installExtension(path)
    }
    contentItem: ColumnLayout {
        TabBar {
            id: sections
            padding: 3
            spacing: 3
            background: Rectangle { radius: 10; color: Qt.alpha(theme.foreground, 0.055) }
            Layout.bottomMargin: 12
            Layout.fillWidth: true
            SectionTab { text: qsTr("Browsing") }
            SectionTab { text: qsTr("Sidebar") }
            SectionTab { text: qsTr("Extensions") }
        }
        StackLayout {
            currentIndex: sections.currentIndex
            Layout.fillWidth: true
            Layout.fillHeight: true
            ColumnLayout {
                spacing: settings.height < 400 ? 5 : 12
                RowLayout {
                    Label { text: qsTr("Search engine"); Layout.fillWidth: true }
                    Choice {
                        model: ["DuckDuckGo", "Google", "Brave"]
                        currentIndex: settings.browser.searchEngine
                        onActivated: index => {
                            settings.browser.searchEngine = index
                            settings.browser.save()
                        }
                    }
                }
                RowLayout {
                    Label { text: qsTr("Archive inactive tabs at startup"); Layout.fillWidth: true }
                    Choice {
                        property var hours: [12, 24, 168, 0]
                        model: [qsTr("12 hours"), qsTr("1 day"), qsTr("7 days"), qsTr("Never")]
                        currentIndex: hours.indexOf(settings.browser.archiveHours)
                        onActivated: index => {
                            settings.browser.archiveHours = hours[index]
                            settings.browser.save()
                        }
                    }
                }
                PreferenceCheck {
                    text: qsTr("Reset pins to their saved pages on startup")
                    checked: settings.browser.resetPins
                    onToggled: {
                        settings.browser.resetPins = checked
                        settings.browser.save()
                    }
                }
                PreferenceCheck {
                    text: qsTr("Place sidebar on the right")
                    checked: settings.browser.sidebarRight
                    onToggled: {
                        settings.browser.sidebarRight = checked
                        settings.browser.save()
                    }
                }
                RowLayout {
                    Label { text: qsTr("Skin"); Layout.fillWidth: true }
                    Choice {
                        objectName: "skinPicker"
                        Accessible.name: qsTr("Skin")
                        readonly property var skins: ["cyberpunk", "omarchy", "spaces"]
                        model: [qsTr("Cyberpunk"), qsTr("Follow Omarchy"), qsTr("Space gradients")]
                        currentIndex: skins.indexOf(settings.browser.skin)
                        onActivated: index => {
                            settings.browser.skin = skins[index]
                            settings.browser.save()
                        }
                    }
                }
                Item { Layout.fillHeight: true }
                Label { text: "Cramarchy  " + Qt.application.version; opacity: 0.72 }
            }
            ColumnLayout {
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Import an Arc or Cramarchy sidebar, Arc Markdown, Chromium Bookmarks JSON or a browser bookmarks HTML file. Existing addresses in the same space are skipped.")
                }
                Button {
                    text: qsTr("Import sidebar…")
                    enabled: !privateMode && !transfer.busy && !settings.browser.damaged
                    onClicked: transfer.choose("import")
                }
                RowLayout {
                    Choice {
                        id: format
                        model: ["Cramarchy JSON", "Bookmarks HTML", "Arc Markdown"]
                    }
                    Button {
                        text: qsTr("Export…")
                        enabled: !privateMode && !transfer.busy
                        onClicked: transfer.choose(["export","exportHTML","exportMarkdown"][format.currentIndex], settings.browser.exportSidebar())
                    }
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: privateMode ? qsTr("Open a regular window to transfer a sidebar.")
                        : qsTr("Exports include addresses from all spaces and profiles. Pins use their saved addresses. Markdown omits titles and combines loose tabs under Favorites.")
                }
                Item { Layout.fillHeight: true }
            }
            ColumnLayout {
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Load a trusted folder once or install an extension for this profile. Extensions can read and change pages. Some Chrome APIs are unavailable.")
                }
                RowLayout {
                    enabled: !privateMode && !transfer.busy
                    Button { text: qsTr("Load once…"); onClicked: transfer.choose("extension") }
                    Button { text: qsTr("Install folder…"); onClicked: transfer.choose("install") }
                    Button { text: qsTr("Install CRX…"); onClicked: transfer.choose("crx") }
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: settings.extensions
                    delegate: RowLayout {
                        required property var modelData
                        width: ListView.view.width
                        Label {
                            Layout.fillWidth: true
                            text: modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                        Button {
                            visible: !!modelData.actionPopupUrl.toString()
                            text: qsTr("Open")
                            onClicked: settings.showAction(modelData)
                        }
                        Button {
                            visible: modelData.isInstalled
                            text: modelData.isEnabled ? qsTr("Disable") : qsTr("Enable")
                            onClicked: {
                                session.enableExtension(settings.account, modelData, !modelData.isEnabled)
                                settings.refreshExtensions()
                            }
                        }
                        Button {
                            text: modelData.isInstalled ? qsTr("Remove") : qsTr("Unload")
                            onClicked: modelData.isInstalled ? settings.manager.uninstallExtension(modelData) : settings.manager.unloadExtension(modelData)
                        }
                    }
                }
            }
        }
        Label {
            visible: text.length > 0
            padding: 10
            background: Rectangle {
                radius: 8
                color: Qt.alpha(theme.accent, 0.09)
                border.color: Qt.alpha(theme.accent, 0.4)
            }
            text: settings.message
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }
    SurfaceDialog {
        id: preview
        actionLabel: qsTr("Import")
        anchors.centerIn: Overlay.overlay
        modal: true
        width: settings.width
        title: qsTr("Import %1 tabs?").arg(settings.candidates.length)
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: ListView {
            implicitHeight: Math.min(320, settings.height - 145)
            clip: true
            model: settings.candidates
            delegate: ItemDelegate {
                required property var modelData
                width: ListView.view.width
                contentItem: Label {
                    text: modelData.spaceName + "   ·   " + (modelData.folder ? modelData.folder + "   ·   " : "") + modelData.url
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                }
            }
        }
        onAccepted: {
            if (settings.browser.mergeSidebar(settings.candidates))
                settings.message = qsTr("Imported %1 tabs.").arg(settings.candidates.length)
            else settings.message = qsTr("Could not save the import. Your sidebar was preserved.")
        }
    }
    Popup {
        id: popup
        background: SurfaceFrame {}
        anchors.centerIn: Overlay.overlay
        width: settings.width - 24
        height: settings.height - 24
        focus: true
        modal: true
        onClosed: action.url = "about:blank"
        contentItem: WebEngineView {
            id: action
            objectName: "extensionAction"
            profile: settings.account
        }
    }
}

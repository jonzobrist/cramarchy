import QtQuick
import QtQuick.Effects
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine
import "sidebar"
import "application"
import "storage"
import "engine"

ApplicationWindow {
    id: win
    readonly property string uiFamily: Qt.fontFamilies().includes("Inter") ? "Inter" : Qt.application.font.family
    font.family: theme.cyberpunk ? uiFamily : Qt.application.font.family
    font.hintingPreference: Font.PreferVerticalHinting
    width: 1250
    height: 780
    minimumWidth: 660
    minimumHeight: 400
    visible: true
    title: { captionRevision; return (privateMode ? qsTr("Private · ") : "") + (current ? caption(current) + " · Cramarchy" : "Cramarchy") }
    color: theme.background
    palette.window: theme.background
    palette.windowText: theme.foreground
    palette.button: theme.cyberpunk ? theme.colors.selection : theme.background
    palette.placeholderText: Qt.alpha(theme.foreground, 0.65)
    palette.buttonText: theme.foreground
    palette.text: theme.foreground
    palette.base: theme.background
    palette.highlight: theme.accent
    palette.highlightedText: theme.accentForeground

    property int searchEngine: 0
    property var routes: []
    property string providers: ""
    property bool chatSearch: false
    readonly property var keywords: session.parseProviders(providers).items || ({})
    SearchEditor { id: searchEditor; browser: win }
    function editSearch() { searchEditor.open() }
    property int saverMode: 0
    readonly property bool downloadsBusy: downloads.busy
    property alias tabSaver: adaptive
    TabSaver { id: adaptive; browser: win }
    property var keepHosts: []
    Performance { id: tasks; browser: win }
    Reader { id: reader }
    function readPage() { reader.read(activePane) }
    function captureRegion() { capture.start(activePane) }
    Capture {
        id: capture
        onCompleted: success => {
            notice.post(success ? qsTr("Image copied") : qsTr("Could not copy image"), !success)
        }
    }
    Notice { id: notice }
    function showTasks() { tasks.open() }
    function manageBackground(now = Date.now()) {
        for (const tab of tabs) {
            const view = pages[tab.id]?.view
            if (!view || view.lifecycleState === WebEngineView.LifecycleState.Discarded) continue
            const idle = now - tab.visited
            const eligible = saverMode > 0 && saverMode < 3 && tab.id !== selectedId && !tab.home && !view.visible &&
                !view.loading && !view.recentlyAudible && !keepHosts.includes(session.hostKey(view.url)) &&
                view.recommendedState !== WebEngineView.LifecycleState.Active && idle >= 300000
            if (eligible && saverMode === 2 && idle >= 1800000 &&
                view.recommendedState === WebEngineView.LifecycleState.Discarded) {
                view.lifecycleState = WebEngineView.LifecycleState.Discarded
            } else if (eligible) view.lifecycleState = WebEngineView.LifecycleState.Frozen
            else if (view.lifecycleState === WebEngineView.LifecycleState.Frozen) view.lifecycleState = WebEngineView.LifecycleState.Active
        }
    }
    Timer { running: win.saverMode > 0 && win.saverMode < 3; interval: 60000; repeat: true; onTriggered: win.manageBackground() }
    property bool quickLinks: false
    property int littleMinutes: 0
    property var littleWindows: []
    Component { id: mini; LittleWindow {} }
    RouteEditor { id: routeEditor; browser: win }
    function editRoutes() { routeEditor.open() }
    function setRoutes(index, hosts) {
        const unique = Array.from(new Set(hosts))
        routes = spaces.map((_, i) => i === index ? unique : (routes[i] || []).filter(host => !unique.includes(host)))
    }
    function openInSpace(url, index) {
        if (index !== space) space = index
        newTab(url)
    }
    function externalLink(url) {
        const hostKey = session.hostKey(url)
        const index = routes.findIndex(hosts => hosts && hosts.includes(hostKey))
        if (index >= 0) openInSpace(url, index)
        else if (quickLinks) littleWindow(url)
        else newTab(url)
    }
    function littleWindow(url = "about:blank") {
        const item = mini.createObject(win, {browser:win, account:profileFor(profileId), engine:engineIndex,
            address:safeUrl(url), archiveMinutes:Qt.binding(() => win.littleMinutes)})
        if (item) littleWindows = littleWindows.concat([item])
    }
    function forgetLittle(item) {
        littleWindows = littleWindows.filter(w => w !== item)
        item.destroy()
    }
    function closeLittleWindows() {
        for (const item of littleWindows.slice()) item.close()
    }
    function archiveLittle(address, title, index) {
        if (safeUrl(address) === "about:blank" || !spaces[index]) return
        const tab = {id:nextId++, space:index, url:address, title, home:"", folder:"", favorite:false, visited:Date.now()}
        archive = [tab].concat(archive).slice(0,session.archiveLimit)
        changed()
    }
    property var boosts: ({})
    function storeBoost(key, config) {
        const next = Object.assign({}, boosts)
        if (config) next[key] = config
        else delete next[key]
        boosts = next
        save()
    }
    function editSpace() { options.open() }
    function editBoost() { boostEditor.edit(activePane) }
    function openSettings() { preferences.open() }
    function showShortcuts() { shortcuts.open() }
    BoostEditor { id: boostEditor; browser: win }
    BrowserMenu { id: mainMenu; browser: win }
    SurfaceDialog {
        id: shortcuts
        anchors.centerIn: parent
        title: "Cramarchy " + Qt.application.version + " · " + qsTr("Keyboard shortcuts")
        width: Math.min(470, parent.width - 40)
        height: Math.min(550, parent.height - 40)
        modal: true
        standardButtons: Dialog.Close
        contentItem: ListView {
            clip: true
            model: [
                ["New shared window", "Ctrl+N"], ["Command bar", "Ctrl+T"], ["Edit address", "Ctrl+L"], ["Private window", "Ctrl+Shift+N"], ["Little Window", "Ctrl+Alt+N"],
                ["Pin or unpin", "Ctrl+D"], ["Close or reset", "Ctrl+W"], ["Reopen", "Ctrl+Shift+T"],
                ["Recent tab", "Ctrl+Shift+A"], ["Tab by position", "Ctrl+1–9"], ["Space by position", "Alt+1–9"],
                ["Toggle sidebar", "Ctrl+S"], ["Split", "Ctrl+\\"], ["Switch pane", "F6"], ["Flip split", "Ctrl+Shift+Y"],
                ["Copy clean link", "Ctrl+Shift+C"], ["Copy Markdown", "Ctrl+Shift+M"], ["Quote selection", "Ctrl+Shift+E"],
                ["Paste and go in address bar", "Ctrl+Shift+V"], ["Find", "Ctrl+F"], ["Find selection", "Ctrl+E"],
                ["Reader", "F9"], ["Capture region", "Ctrl+Shift+X"], ["Task manager", "Shift+Esc"], ["Hard reload", "Ctrl+Shift+R"], ["Boost", "Ctrl+Shift+B"], ["Save page", "Ctrl+Shift+S"],
                ["Print to PDF", "Ctrl+P"], ["History", "Ctrl+H"], ["Downloads", "Ctrl+J"],
                ["Developer tools", "F12"], ["Settings", "Ctrl+,"], ["Quit", "Ctrl+Q"]
            ]
            delegate: RowLayout {
                required property var modelData
                width: ListView.view.width - 14
                height: 32
                Label { text: modelData[0]; Layout.fillWidth: true }
                Label { text: modelData[1]; font.bold: true }
            }
            ScrollBar.vertical: ScrollBar {}
        }
    }
    property var profiles: ["Default"]
    property var profileIds: []
    property var engines: []
    property var palettes: []
    property var connectedProfiles: ({})
    property var downloadFolders: []
    property var saveView: null
    property var savePane: null
    function clearOutputTarget() {
        saveView = null
        savePane = null
    }
    Connections {
        target: win.savePane
        function onGenerationChanged() { win.clearOutputTarget() }
    }
    property var folderTarget: null
    function chooseOutput(type) {
        if (transfer.busy) return
        savePane = activePane
        saveView = activePane.view
        transfer.choose(type)
    }
    function chooseDownloads() {
        if (transfer.busy) return
        folderTarget = activePane.paneProfile
        transfer.choose("downloadFolder")
    }
    Connections {
        target: transfer
        function onBusyChanged() {
            // The portal emits fileChosen synchronously after clearing busy.
            // A cancellation has no fileChosen signal to release the target.
            if (!transfer.busy) Qt.callLater(() => {
                if (!transfer.busy) {
                    win.clearOutputTarget()
                    win.folderTarget = null
                }
            })
        }
        function onFileChosen(action, path) {
            if (action === "downloadFolder" && win.folderTarget) {
                win.folderTarget.downloadPath = path
                const id = win.folderTarget === rightProfile ? 0 : win.folderTarget === leftProfile ? 1 :
                           Number(win.folderTarget.storageName.split("-")[1]) + 1
                if (!privateMode) {
                    win.downloadFolders = win.replaceAt(win.downloadFolders, id, path)
                    win.save()
                }
                win.folderTarget = null
            } else if (win.saveView) {
                if (action === "pdf") win.saveView.printToPdf(path)
                if (action === "page") win.saveView.save(path, WebEngineDownloadRequest.CompleteHtmlSaveFormat)
                win.clearOutputTarget()
            }
        }
    }
    readonly property int profileId: profileIds[space] || 0
    readonly property int engineIndex: Number.isInteger(engines[space]) && engines[space] >= 0 ? engines[space] : searchEngine
    readonly property var colors: [
        ["Lilac", "#d7d9f7", "#f7eae9", "#414ed5"],
        ["Sea", "#bfe3ed", "#e9faf2", "#126575"],
        ["Orchard", "#c8e5c8", "#faf4dc", "#326247"],
        ["Apricot", "#ffddbd", "#fce4ec", "#9c4836"],
        ["Rose", "#f7cddd", "#f7e8ff", "#973469"],
        ["Slate", "#cbd4e3", "#e4ecf4", "#35445e"]
    ]
    readonly property var tint: colors[palettes[space] || 0]
    function profileFor(index) {
        if (!index) return leftProfile
        const profile = session.namedProfile(index)
        if (!connectedProfiles[index]) {
            if (downloadFolders[index + 1]) profile.downloadPath = downloadFolders[index + 1]
            profile.downloadRequested.connect(downloads.receive)
            connectedProfiles[index] = true
        }
        return profile
    }
    function replaceAt(array, index, value) {
        const copy = Array.from(array)
        while (copy.length < index) copy.push(null)
        copy[index] = value
        return copy
    }
    function releasePage(t) { tabHost.release(t.id) }
    function assignProfile(index, id, settings = {}) {
        if (!spaces[index] || !(settings.profiles || profiles)[id]) return false
        const crossing = (profileIds[index] || 0) !== id
        const change = Object.assign({}, settings)
        if (crossing) {
            const reset = t => {
                if (t.space !== index || !t.sleep) return t
                const copy = Object.assign({}, t)
                delete copy.sleep
                return copy
            }
            change.profileIds = replaceAt(profileIds, index, id)
            change.tabs = tabs.map(reset)
            if (archive.some(t => t.space === index && t.sleep)) change.archive = archive.map(reset)
        }
        // Keep the original renderer and account alive until the full edit is durable.
        if (!checkpoint(change)) return false
        if (crossing) for (const t of tabs) if (t.space === index) releasePage(t)
        for (const key of Object.keys(change)) win[key] = change[key]
        published(change)
        if (crossing && space === index) selectTab(selectedId)
        return true
    }
    function createProfile(name) {
        name = name.trim()
        if (!name || profiles.includes(name)) return -1
        profiles = profiles.concat([name])
        saveTimer.restart()
        return profiles.length - 1
    }
    property int archiveHours: 12
    property bool resetPins: false
    // Keys travel with their owners. The engine still uses legacy profile slots.
    property var spaceKeys: [session.newIdentity()]
    property var profileKeys: [session.newIdentity()]
    function alignKeys(names, keys) {
        const seen = new Set()
        return names.map((_, i) => {
            let key = Array.isArray(keys) ? keys[i] : null
            if (typeof key !== "string" || !key || seen.has(key)) key = session.newIdentity()
            seen.add(key)
            return key
        })
    }
    onSpacesChanged: if (spaces.length !== spaceKeys.length) spaceKeys = alignKeys(spaces, spaceKeys)
    onProfilesChanged: if (profiles.length !== profileKeys.length) profileKeys = alignKeys(profiles, profileKeys)
    property var spaces: ["Personal"]
    property int space: 0
    property var tabs: []
    TabHost { id: tabHost; browser: win; factory: tabComponent; container: host }
    readonly property var pages: tabHost.pages
    property var archive: []
    property var history: []
    property bool recovered: false
    property var cinema: null
    property bool wasMaximized: false
    function fullscreen(pane, enabled) {
        if (enabled) {
            wasMaximized = visibility === Window.Maximized
            cinema = pane
            showFullScreen()
        } else {
            cinema = null
            if (wasMaximized) showMaximized()
            else showNormal()
        }
    }
    property int nextId: 1
    property int selectedId: -1
    property bool split: false
    property var paired: null
    readonly property var secondaryPane: paired || right
    readonly property Item pageContainer: host
    property var companions: []
    Component { id: sharedFactory; SharedWindow { browser: win } }
    function newSharedTab(shell, url = "about:blank") {
        if (!companions.includes(shell) || nextId >= 2147483647) return
        const index = tabById.get(shell.selectedId)?.space ?? space
        const item = tabCommands.blank(nextId++, index, safeUrl(url))
        tabs = tabs.concat([item])
        shell.choose(item)
        if (item.url === "about:blank") shell.page?.editAddress()
        saveTimer.restart()
    }
    function openShared(t = null) {
        const shell = sharedFactory.createObject(win)
        if (!shell) return null
        companions = companions.concat([shell])
        shell.show()
        const candidate = t || localTabs.find(item => item.id !== selectedId &&
            item.id !== paired?.tabId && !pages[item.id]?.companion)
        if (candidate) shell.choose(candidate)
        else newSharedTab(shell)
        return shell
    }
    function unpair() {
        if (!paired) return
        const page = paired
        paired = null
        split = false
        page.parent = host
        if (activePane === page) activePane = left
        if (ready) saveTimer.restart()
    }
    function pairTab(item) {
        if (!item || tabById.get(item.id) !== item || item.space !== space ||
            item.id === selectedId || cinema || pages[item.id]?.companion) return false
        const next = livePage(item)
        if (!next) return false
        unpair()
        next.parent = pairHost
        paired = next
        split = true
        next.focusPage()
        if (ready) saveTimer.restart()
        return true
    }
    property bool stacked: false
    property real splitRatio: 0.5
    function flipSplit() {
        stacked = !stacked
        saveTimer.restart()
    }
    property bool sidebar: true
    property real sidebarWidth: 260
    property string skin: "cyberpunk"
    readonly property bool desktopColors: skin !== "spaces"
    Binding { target: theme; property: "cyberpunk"; value: win.skin === "cyberpunk" }
    property bool sidebarRight: false
    property var spaceIcons: []
    readonly property var symbols: ["🎨","🌱","🏔","📚","🌎","🌙","💻","🎵","🎧","💼","🧪","☕","🚀","🏠","🌻","🍎"]
    function spaceIcon(index) { return spaceIcons[index] || symbols[index % symbols.length] }
    property bool ready: false
    property bool damaged: false
    property bool saveFailed: false
    property var left: null
    property var activePane: left
    readonly property var tabById: new Map(tabs.map(t => [t.id,t]))
    readonly property var current: tabById.get(selectedId)
    readonly property var localTabs: tabs.filter(t => t.space === space)
    readonly property string secondaryAddress: split && !paired ? safeUrl(right.view.url.toString()) : "about:blank"
    property int captionRevision: 0
    SidebarRows { id: visibleRows; browser: win }
    SessionWriter { id: writer; browser: win }
    TabCommands { id: tabCommands; browser: win }
    property bool cleanupPending: false
    function finishCleanup() {
        cleanupPending = !session.clearBackup()
    }
    Timer {
        interval: 3000
        running: win.cleanupPending
        repeat: true
        onTriggered: win.finishCleanup()
    }
    function published(change) {
        writer.published(change)
        if (change.tabs || change.profileIds) {
            tabHost.reconcile()
            if (paired && tabById.get(paired.tabId)?.space !== space) unpair()
            if (peek.page && !peek.page.stillAttached()) peek.close()
        }
    }
    function checkpoint(change, clear = false, archiveEdit = null, move = null) {
        if (privateMode) return true
        if (!ready || damaged) return false
        session.acknowledgeWrite()
        saveFailed = !writer.checkpoint(change, clear, archiveEdit, move)
        if (!saveFailed) saveTimer.stop()
        return !saveFailed
    }
    function suspendIdle(id = undefined) { return tabCommands.dispatch("tab.suspend", {id}) }

    function caption(t) {
        return t.alias || t.title || (t.url === "about:blank" ? qsTr("New tab") : t.url)
    }
    function touchTab(t) {
        if (!t) return
        writer.touch(t)
        visibleRows.touch(t.id)
        for (const shell of companions) shell.revision++
        if (t.id === selectedId) captionRevision++
        if (ready) saveTimer.restart()
    }
    function changed() {
        tabs = tabs.slice()
        if (ready) saveTimer.restart()
    }
    function save(wait = true) {
        if (!ready || damaged || privateMode) return false
        // Keep dirty roles in memory while the one asynchronous write drains.
        // Critical checkpoints always wait for the worker, even during a burst.
        if (!wait && session.writePending()) {
            saveTimer.restart()
            return true
        }
        if (wait) session.acknowledgeWrite()
        if (saveFailed) writer.invalidate()
        saveFailed = !writer.write(wait)
        if (!saveFailed) saveTimer.stop()
        return !saveFailed
    }
    function exportSidebar() {
        const exported = tabs.filter(t => t.url !== "about:blank").map(t => ({
            space: t.space, title: t.alias || t.title, url: t.home || t.url, home: t.home,
            folder: t.folder, favorite: t.favorite
        }))
        return JSON.stringify({version: 1, spaces, tabs: exported}, null, 2)
    }
    function mergeSidebar(rows) {
        if (damaged || privateMode) return false
        const previous = {spaces, tabs, nextId}
        const names = spaces.slice()
        const additions = []
        for (const row of rows) {
            if (!names.includes(row.spaceName)) names.push(row.spaceName)
            additions.push({id: nextId++, space: names.indexOf(row.spaceName), url: row.url,
                            home: row.home, title: row.title, folder: row.folder,
                            favorite: row.favorite, visited: Date.now()})
        }
        spaces = names
        tabs = tabs.concat(additions)
        save()
        if (!saveFailed) return true
        spaces = previous.spaces
        tabs = previous.tabs
        nextId = previous.nextId
        return false
    }
    function safeUrl(url) {
        return /^https?:\/\//i.test(url) ? url : "about:blank"
    }
    function expireInactiveTabs() {
        if (archiveHours === 0) return
        const cutoff = Date.now() - archiveHours * 60 * 60 * 1000
        const expired = t => !t.home && t.id !== selectedId && t.id !== paired?.tabId && t.visited < cutoff
        const old = tabs.filter(expired).filter(t => t.url !== "about:blank")
        archive = old.sort((a,b) => b.visited - a.visited).concat(archive).slice(0, session.archiveLimit)
        tabs = tabs.filter(t => !expired(t))
    }
    function selectTab(id) { return tabCommands.dispatch("tab.select", {id}) }
    function livePage(t) {
        const point = t.sleep
        const restore = point && point.url === t.url && point.profile === (profileIds[t.space] || 0) &&
            Number.isFinite(point.x) && Number.isFinite(point.y) && point.zoom >= 0.25 && point.zoom <= 5
        const page = tabHost.activate(t, profileIds[t.space] || 0, restore ? point : null)
        if (!page) return
        if (point) delete t.sleep
        return page
    }
    function activateTab(id) {
        if (peek.visible) peek.close()
        if (cinema && selectedId !== id) cinema.exitFullscreen()
        let t = tabById.get(id)
        if (!t) return
        if (current) { current.visited = Date.now(); writer.touch(current) }
        space = t.space
        if (paired && (paired.tabId === id || tabById.get(paired.tabId)?.space !== space)) unpair()
        pages[id]?.companion?.detach()
        const page = livePage(t)
        if (!page) return
        selectedId = id
        left = page
        if (t.folder) {
            const state = Object.assign({}, folded)
            for (const path of folderPaths(t.folder)) state[space + "/" + path] = false
            folded = state
        }
        Qt.callLater(revealSelected)
        left.focusPage()
        t.visited = Date.now()
        touchTab(t)
        return true
    }
    function revealSelected() {
        if (!list.visible) return
        if (current?.favorite) list.positionViewAtBeginning()
        else {
            const index = visibleRows.positions.get(selectedId) ?? -1
            if (index >= 0) list.positionViewAtIndex(index, ListView.Contain)
        }
    }
    function newTab(url) {
        return tabCommands.dispatch("tab.open", {url:safeUrl(String(url))})
    }
    function switchSpace(index) {
        return tabCommands.dispatch("space.switch", {spaceKey:spaceKeys[index]})
    }
    function reorderSpace(from, to) {
        if (!Number.isInteger(from) || !Number.isInteger(to) || !spaces[from] || !spaces[to]) return false
        if (from === to) return true
        const order = spaces.map((_, i) => i)
        order.splice(to, 0, order.splice(from, 1)[0])
        const remap = []
        order.forEach((old, i) => remap[old] = i)
        const relocate = tab => remap[tab.space] === tab.space ? tab :
            Object.assign({}, tab, {space:remap[tab.space]})
        const change = {
            tabs:tabs.map(relocate),
            routes:order.map(i => routes[i] || []), engines:order.map(i => engines[i] ?? -1),
            profileIds:order.map(i => profileIds[i] || 0), palettes:order.map(i => palettes[i] || 0),
            spaceIcons:order.map(i => spaceIcon(i)), spaceKeys:order.map(i => spaceKeys[i]),
            spaces:order.map(i => spaces[i]), space:remap[space]
        }
        if (archive.some(t => remap[t.space] !== t.space)) change.archive = archive.map(relocate)
        if (!checkpoint(change)) return false
        const folders = {}
        for (const key of Object.keys(folded)) {
            const slash = key.indexOf("/")
            folders[remap[Number(key.slice(0, slash))] + key.slice(slash)] = folded[key]
        }
        folded = folders
        for (const key of Object.keys(change)) win[key] = change[key]
        published(change)
        return true
    }
    function removeSpace(source) {
        return tabCommands.dispatch("space.remove", {sourceKey:spaceKeys[source],
                                                     spaceKey:spaceKeys[source > 0 ? source-1 : 1]})
    }
    // A confirmation can outlive the selected space, a profile assignment
    // or even the original tab. Resolve identities again before committing.
    function spaceTarget(index) {
        return {key:spaceKeys[index], account:profileKeys[profileIds[index] || 0], name:spaces[index]}
    }
    function resolveTarget(target) {
        if (!target || !target.key || !target.account) return -1
        const index = spaceKeys.indexOf(target.key)
        return index >= 0 && spaceTarget(index).account === target.account ? index : -1
    }
    // Keep rendering while an older routine save drains. The command itself
    // still checkpoints before publishing. Do not retain a stale array snapshot.
    property var deferredCommands: []
    function runWhenSaved(action) {
        if (!session.writePending() && !deferredCommands.length) return action()
        deferredCommands.push(action)
        return true
    }
    function drainCommands() {
        const actions = deferredCommands
        deferredCommands = []
        if (saveFailed) return
        for (const action of actions) if (!action() && saveFailed) break
    }
    Connections {
        target: session
        function onWriteDrained() {
            if (win.deferredCommands.length && !session.writePending()) win.drainCommands()
        }
    }
    function confirmedMove(item, destination) {
        const source = spaceTarget(item.space)
        const target = spaceTarget(destination)
        const address = item.url
        const page = pages[item.id]
        return () => runWhenSaved(() => {
            const dest = resolveTarget(target)
            if (dest < 0 || tabById.get(item.id) !== item || pages[item.id] !== page || item.url !== address ||
                    resolveTarget(source) !== item.space) return false
            return moveTab(item, dest).ok
        })
    }
    function mergeSpace(source, destination) {
        return tabCommands.dispatch("space.merge", {sourceKey:spaceKeys[source], spaceKey:spaceKeys[destination]})
    }
    function moveTab(tab, index) {
        return tabCommands.dispatch("tab.move", {id:tab?.id, spaceKey:spaceKeys[index]})
    }
    function archiveToday(keepId = -1) {
        return tabCommands.dispatch("today.archive", {keepId})
    }
    function resetPinsInSpace() {
        for (const t of localTabs) {
            if (!t.home || t.url === t.home) continue
            t.url = t.home
            t.title = ""
            if (pages[t.id]) pages[t.id].view.url = t.home
        }
        changed()
    }
    function pauseMedia() {
        for (const pane of Object.values(pages).concat([right, peek.page])) {
            if (pane) pane.view.runJavaScript("document.querySelectorAll('video,audio').forEach(item => item.pause())", 1)
        }
    }
    function recentTab() {
        const other = tabs.filter(t => t.id !== selectedId).sort((a,b) => b.visited - a.visited)[0]
        if (other) selectTab(other.id)
    }
    function folderToSpace(folder) {
        const members = localTabs.filter(t => t.folder && folderPaths(t.folder).includes(folder))
        if (!members.length) return
        let name = folder
        for (let n = 2; spaces.includes(name); n++) name = folder + " " + n
        const id = spaces.length
        profileIds = replaceAt(profileIds, id, profileId)
        engines = replaceAt(engines, id, engines[space] ?? -1)
        palettes = replaceAt(palettes, id, palettes[space] || 0)
        spaces = spaces.concat([name])
        for (const tab of members) { tab.space = id; tab.folder = tab.folder.slice(folder.length + 1) }
        changed()
        tabHost.reconcile()
        switchSpace(id)
    }
    function pin(t, favorite) {
        if (!t || t.url === "about:blank") return
        if (t.home && t.favorite === favorite) {
            t.home = ""
            t.folder = ""
            t.favorite = false
        } else {
            t.home = t.home || t.url
            t.favorite = favorite
            if (favorite) t.folder = ""
        }
        changed()
    }
    function requestClose(t) {
        if (!t) return
        if (t.home) closeTab(t)
        else if (pages[t.id]) tabHost.requestClose(t.id)
        else {
            const source = spaceTarget(t.space)
            const address = t.url
            runWhenSaved(() => {
                if (tabById.get(t.id) !== t || pages[t.id] || t.home || t.url !== address ||
                        resolveTarget(source) !== t.space) return false
                return closeTab(t).ok
            })
        }
    }
    function closeTab(t) {
        if (!t) return
        if (t.home) {
            selectTab(t.id)
            left.navigate(safeUrl(t.home))
            return
        }
        const result = tabCommands.dispatch("tab.archive", {id:t.id})
        if (result.ok && archive[0] === t) {
            notice.post(qsTr("Tab archived"), false, qsTr("Undo"), () => {
                if (archive.includes(t)) restoreTab(t.id)
            })
        }
        return result
    }
    function pdfFinished(path, ok) {
        if (ok) {
            const folder = session.outputFolder(path)
            notice.post(qsTr("PDF saved"), false, qsTr("Show folder"), () => Qt.openUrlExternally(folder))
        } else notice.post(qsTr("Could not save PDF"), true)
    }
    function restoreTab(id) {
        const target = id === undefined ? archive[0]?.id : id
        if (target !== undefined) return tabCommands.dispatch("tab.restore", {id:target})
    }
    function toggleSplit() {
        if (cinema) cinema.exitFullscreen()
        if (paired) { unpair(); left.focusPage(); return }
        split = !split
        if (split) right.editAddress()
        else left.focusPage()
        saveTimer.restart()
    }
    function openCommand() {
        query.scope = ""
        query.clear()
        command.open()
        query.forceActiveFocus()
    }
    function parseSession(raw) {
        try {
            const state = JSON.parse(raw)
            if (state.version !== 1 || !Array.isArray(state.spaces) || !state.spaces.length
                || !state.spaces.every(name => typeof name === "string" && name.length)
                || !Array.isArray(state.tabs) || !Array.isArray(state.archive)
                || !Number.isSafeInteger(state.nextId) || state.nextId > 2147483647 || typeof state.split !== "boolean")
                return null
            if (state.profiles !== undefined && (!Array.isArray(state.profiles) || !state.profiles.length ||
                !state.profiles.every(n => typeof n === "string" && n.trim()))) return null
            if (state.profileIds !== undefined && (!Array.isArray(state.profileIds) ||
                !state.profileIds.every(i => i === null || (Number.isInteger(i) && i >= 0 && i < (state.profiles?.length || 1))))) return null
            // Session.load validates owner keys and history account references
            // before permitting fallback to any backup.
            if (state.history !== undefined && !Array.isArray(state.history)) return null
            const seen = new Set()
            for (const tab of state.tabs.concat(state.archive)) {
                if (!Number.isSafeInteger(tab.id) || tab.id < 1 || tab.id >= state.nextId
                    || seen.has(tab.id) || !Number.isInteger(tab.space) || !state.spaces[tab.space]
                    || typeof tab.url !== "string" || tab.url !== safeUrl(tab.url)
                    || typeof tab.title !== "string" || typeof tab.folder !== "string"
                    || typeof tab.favorite !== "boolean" || !Number.isFinite(tab.visited)
                    || typeof tab.home !== "string" || (tab.home && tab.home !== safeUrl(tab.home)))
                    return null
                seen.add(tab.id)
            }
            if (!state.tabs.some(t => t.id === state.selectedId)) return null
            return state
        } catch (error) { return null }
    }
    function rememberPage(address, pageTitle, account = profileId) {
        const url = safeUrl(address)
        if (url === "about:blank" || privateMode) return
        history = [{ url, title: pageTitle, account }].concat(history.filter(h => h.url !== url || (h.account || 0) !== account)).slice(0, 500)
        saveTimer.restart()
    }
    function cycleTab(step) {
        if (!chooser.visible) {
            if (peek.visible || localTabs.length < 2 || !current) return
            chooser.order = [current].concat(localTabs.filter(t => t.id !== selectedId)
                .sort((a,b) => b.visited - a.visited))
            choices.currentIndex = 0
            chooser.open()
        }
        const count = chooser.order.length
        choices.currentIndex = (choices.currentIndex + step + count) % count
    }

    Popup {
        id: chooser
        property var order: []
        anchors.centerIn: Overlay.overlay
        width: Math.min(440, win.width - 32)
        height: Math.min(win.height - 32, 20 + Math.min(7, order.length) * 56)
        padding: 10
        modal: true
        focus: true
        dim: false
        onOpened: choices.forceActiveFocus()
        onClosed: order = []
        Connections {
            target: win
            function onActiveChanged() { if (!win.active) chooser.close() }
            function onSpaceChanged() { chooser.close() }
            function onSelectedIdChanged() { chooser.close() }
        }
        function commit(index) {
            const id = order[index]?.id
            close()
            if (id !== win.selectedId && win.localTabs.some(t => t.id === id))
                win.selectTab(id)
        }
        background: Rectangle {
            radius: 16
            color: win.desktopColors ? theme.background : "#faf9ff"
            border.color: Qt.alpha(win.ink, 0.24)
        }
        contentItem: ListView {
            id: choices
            clip: true
            model: chooser.order
            keyNavigationWraps: true
            Keys.onReleased: event => {
                if (event.key === Qt.Key_Control && !event.isAutoRepeat) {
                    event.accepted = true
                    chooser.commit(currentIndex)
                }
            }
            Keys.onReturnPressed: chooser.commit(currentIndex)
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: choices.width
                height: 56
                radius: 9
                color: ListView.isCurrentItem ? Qt.alpha(theme.accent, 0.22)
                    : pointer.hovered ? Qt.alpha(win.ink, 0.08) : "transparent"
                HoverHandler { id: pointer }
                TapHandler { onTapped: chooser.commit(index) }
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 12
                    SiteMark { tab: modelData; Layout.preferredWidth: 24; Layout.preferredHeight: 24 }
                    ColumnLayout {
                        spacing: 1
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: win.caption(modelData)
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: win.ink
                            font.weight: Font.DemiBold
                        }
                        Text {
                            Layout.fillWidth: true
                            text: session.siteName(modelData.url)
                            visible: !!text
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: Qt.alpha(win.ink, 0.75)
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }
    }
    Component.onCompleted: {
        const raw = session.load()
        if (raw || session.load(true)) {
            let state = parseSession(raw)
            if (state) {
                session.rememberSession(raw)
                if (session.sqlite) finishCleanup()
            }
            else {
                state = parseSession(session.load(true))
                recovered = !!state
                damaged = !state
            }
            if (state) {
                if ([0, 1, 2].includes(state.searchEngine)) searchEngine = state.searchEngine
                if ([0, 12, 24, 168].includes(state.archiveHours)) archiveHours = state.archiveHours
                sidebar = state.sidebar !== false
                skin = ["cyberpunk", "omarchy", "spaces"].includes(state.skin) ? state.skin
                    : state.desktopColors === true ? "omarchy" : "cyberpunk"
                sidebarRight = state.sidebarRight === true
                if (Number.isFinite(state.sidebarWidth)) sidebarWidth = session.sidebarWidth(state.sidebarWidth)
                resetPins = state.resetPins === true
                if (resetPins) {
                    for (let t of state.tabs) {
                        if (t.home && t.home !== t.url) {
                            t.url = t.home
                            t.title = ""
                        }
                    }
                }
                if (Array.isArray(state.downloadFolders)) {
                    downloadFolders = state.downloadFolders.map(path => typeof path === "string" && path.startsWith("/") ? path : "")
                    if (downloadFolders[0]) rightProfile.downloadPath = downloadFolders[0]
                    if (downloadFolders[1]) leftProfile.downloadPath = downloadFolders[1]
                }
                if (state.boosts && typeof state.boosts === "object") boosts = state.boosts
                profiles = state.profiles || ["Default"]
                if (Array.isArray(state.engines)) engines = state.engines.map(i => [0,1,2].includes(i) ? i : -1)
                if (Array.isArray(state.palettes)) palettes = state.palettes.map(i => Number.isInteger(i) && colors[i] ? i : 0)
                spaces = state.spaces
                spaceKeys = alignKeys(spaces, state.spaceKeys)
                profileKeys = alignKeys(profiles, state.profileKeys)
                if (state.profileOwnership) {
                    // Session.load already checked the directory slots and legacy mirror.
                    const owners = new Map(state.profileOwnership.links)
                    const indices = new Map(profileKeys.map((key,i) => [key,i]))
                    profileIds = spaceKeys.map(key => indices.get(owners.get(key)))
                } else profileIds = state.profileIds || []
                if (Array.isArray(state.routes)) routes = spaces.map((_, i) =>
                    Array.isArray(state.routes[i]) ? state.routes[i].filter(h => typeof h === "string" && h && session.routeHost(h) === h) : [])
                if (typeof state.providers === "string" && !session.parseProviders(state.providers).error)
                    providers = state.providers
                if ([0,1,2,3].includes(state.saverMode)) saverMode = state.saverMode
                if (Array.isArray(state.keepHosts)) keepHosts = state.keepHosts.filter(h => typeof h === "string" && session.routeHost(h))
                chatSearch = state.chatSearch === true
                quickLinks = state.quickLinks === true
                if ([5,15,60,720].includes(state.littleMinutes)) littleMinutes = state.littleMinutes
                if (Array.isArray(state.spaceIcons)) spaceIcons = state.spaceIcons.map(icon => symbols.includes(icon) ? icon : "")
                nextId = state.nextId
                // Resolve validated keys once. Runtime commands use positions and
                // regenerate the persistence fields from their proposed order.
                if (state.tabOwnershipVersion === 1) {
                    const positions = new Map(spaceKeys.map((key,i) => [key,i]))
                    for (const rows of [state.tabs, state.archive]) for (const t of rows) {
                        t.space = positions.get(t.spaceKey)
                        delete t.spaceKey
                    }
                }
                archive = state.archive
                tabs = state.tabs
                if (Array.isArray(state.history)) {
                    if (state.historyOwnershipVersion === 1) {
                        const slots = new Map(profileKeys.map((key,i) => [key,i]))
                        for (const visit of state.history) {
                            visit.account = slots.get(visit.profileKey)
                            delete visit.profileKey
                        }
                    }
                    history = state.history.slice(0, 500)
                }
                stacked = state.stacked === true
                if (Number.isFinite(state.splitRatio)) splitRatio = Math.max(0.2, Math.min(0.8, state.splitRatio))
                split = state.split
                selectTab(state.selectedId)
                if (split && state.pairedTabId) {
                    if (!pairTab(tabById.get(state.pairedTabId))) split = false
                } else if (split) right.view.url = safeUrl(state.secondary)
                expireInactiveTabs()
            }
        }
        if (!left) newTab("about:blank")
        ready = true
        saveTimer.restart()
    }
    Library {
        id: library
        profileKey: win.profileKeys[win.profileId] || ""
        history: win.history.filter(h => (h.account || 0) === win.profileId)
        archive: win.archive
        onVisit: url => win.newTab(url)
        onRestore: tabId => win.restoreTab(tabId)
        onClearArchive: {
            const change = {archive:[]}
            if (win.checkpoint(change, true)) {
                win.archive = change.archive
                win.published(change)
                win.finishCleanup()
            }
        }
        onClearHistory: {
            const retained = win.history.filter(h => (h.account || 0) !== win.profileId)
            if (win.checkpoint({history:retained}, true)) {
                win.history = retained
                win.published({history:retained})
                win.finishCleanup()
            }
        }
    }
    Preferences { id: preferences; browser: win; objectName: "preferences" }
    Shortcut { sequence: "Ctrl+,"; onActivated: preferences.open() }
    Downloads { id: downloads }
    Shortcut { sequence: "Ctrl+J"; onActivated: downloads.open() }
    property bool confirmExit: false
    SurfaceDialog {
        id: exitPrompt
        actionLabel: qsTr("Quit")
        anchors.centerIn: parent
        title: qsTr("Cancel downloads and quit?")
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: {
            win.confirmExit = true
            win.close()
        }
    }
    onClosing: event => {
        if (downloads.busy && !confirmExit) {
            event.accepted = false
            exitPrompt.open()
        } else {
            session.acknowledgeWrite()
            if (deferredCommands.length) drainCommands()
            for (const shell of companions.slice()) shell.close()
            closeLittleWindows()
            save()
        }
    }
    Timer {
        id: saveTimer
        interval: 300
        onTriggered: win.save(false)
        onRunningChanged: {
            if (running && !flushDeadline.running) flushDeadline.start()
            else if (!running && !ready) flushDeadline.stop()
        }
    }
    Timer { id: flushDeadline; interval: 2000; onTriggered: if (saveTimer.running) win.save(false) }

    Shortcut { sequence: "Escape"; enabled: !!win.cinema; onActivated: win.cinema.exitFullscreen() }
    Shortcut { sequence: "F9"; onActivated: win.readPage() }
    Shortcut { sequence: "Ctrl+Shift+X"; onActivated: win.captureRegion() }
    Shortcut { sequence: "Shift+Esc"; onActivated: win.showTasks() }
    Shortcut { sequence: "Ctrl+Alt+N"; onActivated: win.littleWindow() }
    Shortcut { sequence: "Ctrl+Shift+N"; onActivated: session.openPrivateWindow() }
    Shortcut { sequence: "Ctrl+H"; onActivated: library.showSection(0) }
    Shortcut { sequence: "Ctrl+F"; onActivated: win.activePane.findInPage() }
    Shortcut { sequence: "Ctrl+Tab"; onActivated: win.cycleTab(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; onActivated: win.cycleTab(-1) }
    Shortcut { sequence: "Alt+Left"; onActivated: win.activePane.view.goBack() }
    Shortcut { sequence: "Alt+Right"; onActivated: win.activePane.view.goForward() }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; onActivated: win.activePane.zoom(1) }
    Shortcut { sequence: "Ctrl+-"; onActivated: win.activePane.zoom(-1) }
    Shortcut { sequence: "Ctrl+0"; onActivated: win.activePane.view.zoomFactor = 1 }
    Shortcut {
        sequence: "Ctrl+Shift+C"
        onActivated: if (session.copyCleanUrl(win.activePane.view.url)) notice.post(qsTr("Link copied"))
    }
    Shortcut { sequence: "Ctrl+L"; onActivated: win.activePane.editAddress() }
    Shortcut { sequence: "Ctrl+T"; onActivated: win.openCommand() }
    Shortcut { sequence: "Ctrl+N"; onActivated: win.openShared() }
    Shortcut { sequence: "Ctrl+W"; onActivated: peek.visible ? peek.close() : win.activePane === win.secondaryPane ? win.toggleSplit() : win.requestClose(win.current) }
    Shortcut { sequence: "Ctrl+Shift+T"; onActivated: win.restoreTab() }
    Shortcut { sequence: "Ctrl+D"; enabled: win.activePane !== win.secondaryPane; onActivated: win.pin(win.current, false) }
    Shortcut { sequence: "Ctrl+S"; onActivated: win.sidebar = !win.sidebar }
    Shortcut { sequence: "Ctrl+\\"; onActivated: win.toggleSplit() }
    Shortcut { sequence: "F1"; onActivated: win.showShortcuts() }
    Shortcut { sequence: "Ctrl+Shift+B"; onActivated: win.editBoost() }
    Shortcut { sequence: "Ctrl+P"; onActivated: win.chooseOutput("pdf") }
    Shortcut { sequence: "Ctrl+Shift+S"; onActivated: win.chooseOutput("page") }
    Shortcut { sequence: "F12"; onActivated: win.activePane.toggleTools() }
    Shortcut { sequence: "Ctrl+Shift+I"; onActivated: win.activePane.toggleTools() }
    Shortcut { sequence: "Ctrl+Shift+A"; onActivated: win.recentTab() }
    Shortcut { sequence: "Ctrl+Shift+R"; onActivated: win.activePane.view.reloadAndBypassCache() }
    Shortcut { sequence: "Ctrl+Shift+M"; onActivated: win.copyMarkdown() }
    Shortcut { sequence: "Ctrl+Shift+E"; onActivated: win.copyQuote() }
    Shortcut { sequence: "Ctrl+Shift+V"; enabled: !!win.activePane?.editingAddress; onActivated: win.pasteAndGo() }
    Shortcut { sequence: "Ctrl+E"; onActivated: win.activePane.findSelection() }
    Shortcut { sequence: "Ctrl+R"; onActivated: win.activePane.view.reload() }
    Shortcut { sequence: "Ctrl+Shift+1"; enabled: win.split && !win.cinema; onActivated: win.left.focusPage() }
    Shortcut { sequence: "Ctrl+Shift+2"; enabled: win.split && !win.cinema; onActivated: win.secondaryPane.focusPage() }
    Shortcut { sequence: "Ctrl+Shift+Y"; enabled: win.split && !win.cinema; onActivated: win.flipSplit() }
    Shortcut { sequence: "F6"; onActivated: win.split && win.activePane === win.left ? win.secondaryPane.focusPage() : win.left.focusPage() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }

    function showPeek(url, request = null) {
        if (safeUrl(url) === "about:blank" || peek.visible) return
        peek.origin = spaceKeys[space]
        const preview = tabComponent.createObject(peekHost, {tabId: -1, accountId: profileId})
        if (!preview) return
        peek.page = preview
        peek.open()
        if (request) request.openIn(preview.view)
        else preview.navigate(url)
    }
    function promotePeek() {
        const preview = peek.page
        if (!preview || safeUrl(preview.view.url.toString()) === "about:blank") return
        const target = spaceKeys.indexOf(peek.origin)
        if (target < 0 || (profileIds[target] || 0) !== preview.accountId) {
            peek.close()
            return
        }
        const tab = {id:nextId++, space:target, title:preview.view.title, url:preview.view.url.toString(),
                     favorite:false, folder:"", home:"", visited:Date.now()}
        peek.page = null
        tabs = tabs.concat([tab])
        tabHost.attach(preview, tab.id)
        peek.close()
        selectTab(tab.id)
    }
    Popup {
        id: peek
        property var page: null
        property string origin: ""
        anchors.centerIn: parent
        width: Math.min(win.width - 48, 1024)
        height: win.height - 74
        padding: 9
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: {
            if (page) { page.cancelOperations(); page.destroy(); page = null }
            if (win.left) win.left.focusPage()
        }
        background: Rectangle { color: theme.background; radius: 13 }
        contentItem: ColumnLayout {
            RowLayout {
                Label { text: qsTr("Peek"); font.bold: true; Layout.fillWidth: true }
                Button { text: qsTr("Open as tab"); onClicked: win.promotePeek() }
                Button { text: qsTr("Close"); onClicked: peek.close() }
            }
            Item { id: peekHost; Layout.fillHeight: true; Layout.fillWidth: true }
        }
    }
    Component {
        id: tabComponent
        BrowserPane {
            onPdfFinished: (path, ok) => win.pdfFinished(path, ok)
            id: tab
            property var resumePoint: null
            property double nextSleepProbe: 0
            opensInToday: target => !companion && tabId > 0 && visible && !!win.tabById.get(tabId)?.home && session.pinOpensTab(target, win.tabById.get(tabId).url)
            onNewTodayTab: target => { if (stillAttached() && visible && !rendererLost) win.newTab(target) }
            required property int tabId
            anchors.fill: parent
            objectName: "left"
            desktopColors: win.desktopColors
            boosts: win.boosts
            toolbarColor: win.tint[3]
            allowSplit: !companion
            view.settings.fullScreenSupportEnabled: !companion
            splitMode: !companion && win.split
            onToggleSidebar: { if (companion) companion.sidebar = !companion.sidebar; else { win.sidebar = !win.sidebar; saveTimer.restart() } }
            onToggleSplit: if (!companion) win.toggleSplit()
            required property int accountId
            paneProfile: win.profileFor(accountId)
            searchEngine: win.engineIndex
            onPageVisited: (address, pageTitle) => {
                if (!stillAttached() || rendererLost || address !== view.url.toString()) return
                nextSleepProbe = 0
                const point = resumePoint
                resumePoint = null
                if (point && address === point.url && accountId === point.profile)
                    view.runJavaScript("if(location.href===" + JSON.stringify(point.url) + ")window.scrollTo(" + point.x + "," + point.y + ")",1)
                win.rememberPage(address, pageTitle, accountId)
            }
            function stillAttached() {
                if (tabId >= 0) return tabHost.owns(tab)
                const index = win.spaceKeys.indexOf(peek.origin)
                return peek.page === tab && index >= 0 && (win.profileIds[index] || 0) === accountId
            }
            onRendererLostChanged: if (rendererLost) {
                resumePoint = null
                if (win.cinema === tab) win.fullscreen(tab, false)
            }
            onFullscreenChangedByPage: enabled => {
                if (stillAttached() && (enabled ? visible && !rendererLost : win.cinema === tab))
                    win.fullscreen(tab, enabled)
            }
            property var companion: null
            visible: tabId < 0 || win.selectedId === tabId || win.paired === tab || !!companion
            selected: !!companion || win.activePane === tab
            onActivated: if (!companion && visible && stillAttached()) win.activePane = tab
            view.settings.focusOnNavigationEnabled: false
            onCloseRequested: {
                if (!stillAttached() || rendererLost) return
                if (tabId < 0) peek.close()
                else win.closeTab(win.tabById.get(tabId))
            }
            onOpenLink: request => {
                if (companion && stillAttached() && !rendererLost) {
                    if (win.safeUrl(request.requestedUrl.toString()) !== "about:blank") win.newSharedTab(companion, request.requestedUrl.toString())
                    return
                }
                if (!stillAttached() || rendererLost || !visible || accountId !== win.profileId) return
                if (tabId > 0 && request.destination === WebEngineNewWindowRequest.InNewWindow &&
                    win.safeUrl(request.requestedUrl.toString()) !== "about:blank") {
                    win.showPeek(request.requestedUrl.toString(), request)
                    return
                }
                if (tabId < 0) win.promotePeek()
                win.newTab("about:blank")
                request.openIn(win.left.view)
            }
            Connections {
                target: tab.view
                function onUrlChanged() {
                    const item = win.tabById.get(tab.tabId)
                    if (item && !tab.rendererLost && tabHost.owns(tab) && win.ready) {
                        item.url = win.safeUrl(tab.view.url.toString())
                        win.touchTab(item)
                    }
                }
                function onTitleChanged() {
                    const item = win.tabById.get(tab.tabId)
                    if (item && !tab.rendererLost && tabHost.owns(tab) && item.url !== "about:blank") {
                        item.title = tab.view.title
                        win.touchTab(item)
                    }
                }
            }
        }
    }

    readonly property color ink: desktopColors ? theme.foreground : "#221e31"
    readonly property var metric: session.tabMetrics
    readonly property var favorites: localTabs.filter(t => t.favorite)
    property var folded: ({})
    readonly property var rows: {
        const result = []
        const folders = new Map()
        const today = []
        for (const t of localTabs) {
            if (t.favorite) continue
            if (t.folder) {
                let branch = folders
                let node
                for (const path of folderPaths(t.folder)) {
                    if (!branch.has(path)) branch.set(path, {tabs:[], children:new Map()})
                    node = branch.get(path)
                    branch = node.children
                }
                node.tabs.push(t)
            } else if (t.home) result.push({tab:t})
            else today.push({tab:t})
        }
        function append(branch, depth) {
            branch.forEach((node, path) => {
                result.push({folder:path, depth})
                if (folded[space + "/" + path]) return
                for (const t of node.tabs) result.push({tab:t, child:true, depth:depth + 1})
                append(node.children, depth + 1)
            })
        }
        append(folders, 0)
        if (result.length) result.push({divider:true})
        return result.concat(today)
    }
    // Keep the legacy folder string on disk. Bound nesting for imported names.
    function folderPaths(name) {
        const paths = []
        for (let i = 1; i < name.length - 1 && paths.length < 7; ++i)
            if (name[i] === "/") paths.push(name.slice(0,i))
        paths.push(name)
        return paths
    }
    property var marked: []
    onSpaceChanged: marked = []
    function markTab(t) {
        marked = marked.includes(t.id) ? marked.filter(id => id !== t.id) : marked.concat([t.id])
    }
    function selection(t) {
        return marked.includes(t.id) ? localTabs.filter(item => marked.includes(item.id)) : [t]
    }
    function organize(items, destination, folder) {
        if (!items.length || destination < 0 || destination >= spaces.length ||
            (profileIds[destination] || 0) !== profileId ||
            items.some(t => tabById.get(t.id) !== t || t.space !== space ||
                (folder !== undefined && t.url === "about:blank"))) return false
        const origin = spaceTarget(space)
        const target = spaceTarget(destination)
        const ids = new Set(items.map(t => t.id))
        const change = {tabs:tabs.map(t => {
            if (!ids.has(t.id)) return t
            const moved = Object.assign({}, t, {space:destination})
            if (folder !== undefined) {
                moved.folder = folder
                moved.home = t.home || t.url
                moved.favorite = false
            }
            return moved
        })}
        if (ids.has(selectedId)) change.space = destination
        if (!checkpoint(change)) return false
        tabs = change.tabs
        if (change.space !== undefined) space = destination
        published(change)
        marked = []
        const moved = change.tabs.filter(t => ids.has(t.id))
        const previous = new Map(items.map(t => [t.id, {home:t.home, folder:t.folder, favorite:t.favorite}]))
        const snapshot = moved.map(t => [t, t.folder, t.home, t.favorite])
        notice.post(qsTr("Moved %n tab(s)", "", items.length), false, qsTr("Undo"), () => {
            const from = resolveTarget(origin)
            const to = resolveTarget(target)
            if (from < 0 || to < 0 || snapshot.some(([t,path,home,favorite]) =>
                tabById.get(t.id) !== t || t.space !== to || t.folder !== path ||
                t.home !== home || t.favorite !== favorite)) {
                notice.post(qsTr("Tabs changed. Move could not be undone."), true)
                return
            }
            const undo = {tabs:tabs.map(t => ids.has(t.id) ?
                Object.assign({}, t, previous.get(t.id), {space:from}) : t)}
            if (ids.has(selectedId)) undo.space = from
            if (!checkpoint(undo)) return
            tabs = undo.tabs
            if (undo.space !== undefined) space = from
            published(undo)
            Qt.callLater(revealSelected)
        })
        Qt.callLater(revealSelected)
        return true
    }
    function sendToSpace(item, index) {
        if (!item || item.space !== space || item.space === index || tabById.get(item.id) !== item) return
        const group = selection(item)
        if ((profileIds[index] || 0) !== profileId) {
            if (group.length > 1) {
                notice.post(qsTr("Move tabs to another profile individually"), true)
                return
            }
            crossMove.commit = confirmedMove(item, index)
            crossMove.open()
        } else if (group.length > 1) organize(group, index)
        else confirmedMove(item, index)()
    }
    function sameSection(a, b) {
        return !!a && !!b && a !== b && a.space === space && b.space === space &&
            !a.favorite && !b.favorite && a.folder === b.folder && !!a.home === !!b.home &&
            tabById.get(a.id) === a && tabById.get(b.id) === b
    }
    function reorderTabs(source, target) {
        if (!sameSection(source, target)) return false
        // Rotate just this section. Folder order depends on the first member's
        // position, and other spaces can be interleaved in the stored array.
        const group = localTabs.filter(t => t === source || sameSection(source, t))
        const destination = group.indexOf(target)
        group.splice(group.indexOf(source), 1)
        group.splice(destination, 0, source)
        let i = 0
        tabs = tabs.map(t => t === source || sameSection(source, t) ? group[i++] : t)
        if (ready) saveTimer.restart()
        return true
    }
    function foldAll(collapse) {
        const state = Object.assign({}, folded)
        for (const tab of localTabs) if (tab.folder) for (const path of folderPaths(tab.folder)) state[space + "/" + path] = collapse
        folded = state
    }
    function setMute(tab, mute) {
        tab.muted = mute
        if (pages[tab.id]) pages[tab.id].view.audioMuted = mute
        touchTab(tab)
    }
    function unload(tab) {
        if (!tab || tab.id === selectedId || !pages[tab.id]) return
        tabHost.release(tab.id)
        changed()
    }
    function jumpToTab(number) {
        const ordered = favorites.concat(rows.filter(r => !!r.tab).map(r => r.tab))
        const t = ordered[number === 9 ? ordered.length - 1 : number - 1]
        if (t) selectTab(t.id)
    }
    Instantiator {
        model: 9
        delegate: QtObject {
            required property int index
            property Shortcut tabKey: Shortcut { sequence: "Ctrl+" + (index + 1); onActivated: win.jumpToTab(index + 1) }
            property Shortcut spaceKey: Shortcut {
                sequence: "Alt+" + (index + 1)
                enabled: index < win.spaces.length
                onActivated: win.switchSpace(index)
            }
        }
    }
    function tabMenu(tab, anchor) {
        actions.tabItem = tab
        actions.popup(anchor, 0, anchor.height)
    }
    component SiteMark: Item {
        id: badge
        required property var tab
        readonly property string domain: session.siteName(tab.home || tab.url).replace(/^www[.]/, "")
        readonly property int tone: (domain.charCodeAt(0) + domain.length * 3) % 6 || 0
        readonly property color tint: ["#72e5dc", "#c6abff", "#ffadbd", "#ffce83", "#91c3ff", "#9de39d"][tone]
        Image {
            id: mark
            anchors.fill: parent
            sourceSize: Qt.size(32,32)
            mipmap: true
            smooth: true
            source: win.pages[badge.tab.id]?.view.icon || ""
        }
        Rectangle {
            visible: mark.status !== Image.Ready
            anchors.fill: parent
            radius: Math.round(width * 0.31)
            antialiasing: true
            color: theme.cyberpunk ? Qt.alpha(badge.tint, 0.16) : Qt.alpha(win.ink, 0.09)
            Text {
                anchors.centerIn: parent
                font.family: win.font.family
                renderType: Text.NativeRendering
                font.pixelSize: Math.round(parent.width * 0.66)
                font.weight: Font.DemiBold
                color: theme.cyberpunk ? badge.tint : win.ink
                text: (badge.domain[0] || "+").toUpperCase()
            }
        }
    }
    SurfaceDialog {
        id: renameTab
        property var tab
        anchors.centerIn: parent
        title: qsTr("Rename tab")
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField {
            id: tabName
            width: 310
            placeholderText: qsTr("Use page title")
            onAccepted: renameTab.accept()
        }
        onOpened: {
            tabName.text = tab.alias || tab.title
            tabName.forceActiveFocus()
            tabName.selectAll()
        }
        onAccepted: { tab.alias = tabName.text.trim(); win.touchTab(tab) }
    }
    component Confirmation: SurfaceDialog {
        id: confirmation
        required property string message
        anchors.centerIn: parent
        width: Math.min(416, win.width - 48)
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Label {
            text: confirmation.message
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
        }
    }
    Confirmation {
        id: unloadDialog
        actionLabel: qsTr("Unload")
        property var tab
        title: qsTr("Unload background tab?")
        message: qsTr("Unsaved edits and navigation history will be lost.")
        onAccepted: win.unload(tab)
    }
    Confirmation {
        id: erase
        actionLabel: qsTr("Clear data")
        property var profile
        title: qsTr("Clear cookies and HTTP cache?")
        message: qsTr("This signs you out of sites across the current profile. Local storage remains.")
        onAccepted: { session.clearCookies(profile); profile.clearHttpCache() }
    }
    Confirmation {
        id: batch
        actionLabel: resetting ? qsTr("Reset pins") : qsTr("Archive")
        property int keepId: -1
        property bool resetting: false
        function start(keep, reset) { keepId = keep; resetting = reset; open() }
        title: resetting ? qsTr("Return pins to saved addresses?") :
               keepId < 0 ? qsTr("Archive Today in this space?") : qsTr("Archive other Today tabs?")
        message: qsTr("Unsaved page edits will be lost. Other spaces stay open.")
        onAccepted: resetting ? win.resetPinsInSpace() : win.archiveToday(keepId)
    }
    SurfaceDialog {
        id: editPin
        property var tab
        anchors.centerIn: parent
        title: qsTr("Edit pinned address")
        modal: true
        standardButtons: Dialog.Save | Dialog.Cancel
        onOpened: { pinnedAddress.text = tab.home; pinnedAddress.forceActiveFocus(); pinnedAddress.selectAll() }
        TextField { id: pinnedAddress; width: 360; placeholderText: "https://example.org" }
        Binding { target: editPin.standardButton(Dialog.Save); property: "enabled"; value: !!session.validPin(pinnedAddress.text) }
        onAccepted: {
            const url = session.validPin(pinnedAddress.text)
            if (!url) return
            tab.home = url
            win.changed()
        }
    }
    SurfaceMenu {
        id: folderActions
        property string folder
        ActionRow {
            text: qsTr("Copy all links")
            onTriggered: {
                const links = win.localTabs.filter(t => t.folder && win.folderPaths(t.folder).includes(folderActions.folder)).map(t => t.home || t.url)
                if (session.copyLinks(links)) notice.post(qsTr("Links copied"))
            }
        }
        ActionRow { text: qsTr("Turn folder into space"); onTriggered: win.folderToSpace(folderActions.folder) }
    }
    SurfaceMenu {
        id: actions
        property var tabItem
        ActionRow {
            text: qsTr("Rename tab…")
            onTriggered: { renameTab.tab = actions.tabItem; renameTab.open() }
        }
        ActionRow {
            text: qsTr("Restore page title")
            visible: !!actions.tabItem?.alias
            onTriggered: { actions.tabItem.alias = ""; win.touchTab(actions.tabItem) }
        }
        ActionRow {
            text: qsTr("Peek")
            enabled: actions.tabItem?.url !== "about:blank"
            onTriggered: win.showPeek(actions.tabItem.url)
        }
        ActionRow {
            visible: !!actions.tabItem?.home
            text: qsTr("Edit pinned address…")
            onTriggered: { editPin.tab = actions.tabItem; editPin.open() }
        }
        ActionRow {
            text: qsTr("Archive other Today tabs…")
            onTriggered: batch.start(actions.tabItem.id, false)
        }
        ActionRow { text: qsTr("Duplicate tab"); onTriggered: win.newTab(actions.tabItem.url) }
        ActionRow {
            text: qsTr("Split with current tab")
            enabled: !!actions.tabItem && actions.tabItem.id !== win.selectedId && !win.pages[actions.tabItem.id]?.companion
            onTriggered: win.pairTab(actions.tabItem)
        }
        ActionRow {
            text: qsTr("Open in shared window")
            enabled: !!actions.tabItem && actions.tabItem.id !== win.selectedId && actions.tabItem.id !== win.paired?.tabId && !win.pages[actions.tabItem.id]?.companion
            onTriggered: win.openShared(actions.tabItem)
        }
        ActionRow {
            text: qsTr("Open URL in second profile")
            enabled: actions.tabItem?.url !== "about:blank"
            onTriggered: {
                win.unpair()
                if (!win.split) win.toggleSplit()
                right.navigate(actions.tabItem.url)
            }
        }
        ActionRow {
            text: actions.tabItem?.muted ? qsTr("Unmute tab") : qsTr("Mute tab")
            onTriggered: win.setMute(actions.tabItem, !actions.tabItem.muted)
        }
        ActionRow {
            text: qsTr("Unload tab…")
            enabled: actions.tabItem?.id !== win.selectedId && !!win.pages[actions.tabItem?.id]
            onTriggered: { unloadDialog.tab = actions.tabItem; unloadDialog.open() }
        }
        ActionDivider {}
        ActionRow {
            enabled: actions.tabItem?.url !== "about:blank"
            text: actions.tabItem?.home && !actions.tabItem.favorite ? qsTr("Unpin") : qsTr("Pin tab")
            onTriggered: win.pin(actions.tabItem, false)
        }
        ActionRow {
            enabled: actions.tabItem?.url !== "about:blank"
            text: actions.tabItem?.favorite ? qsTr("Remove from favorites") : qsTr("Add to favorites")
            onTriggered: win.pin(actions.tabItem, true)
        }
        ActionRow {
            text: qsTr("Move to folder…")
            enabled: actions.tabItem?.url !== "about:blank"
            onTriggered: naming.start(actions.tabItem)
        }
        SurfaceMenu {
            id: spaceTargets
            title: qsTr("Move to space")
            enabled: win.spaces.length > 1
            Instantiator {
                model: win.spaces
                delegate: ActionRow {
                    required property string modelData
                    required property int index
                    text: modelData
                    enabled: actions.tabItem?.space !== index
                    onTriggered: win.sendToSpace(actions.tabItem, index)
                }
                onObjectAdded: (index, object) => spaceTargets.insertItem(index, object)
                onObjectRemoved: (index, object) => spaceTargets.removeItem(object)
            }
        }
        ActionRow {
            text: qsTr("Set current page as pin")
            visible: !!actions.tabItem?.home && actions.tabItem.home !== actions.tabItem.url
            enabled: actions.tabItem?.url !== "about:blank"
            onTriggered: {
                actions.tabItem.home = actions.tabItem.url
                win.changed()
            }
        }
        ActionRow {
            text: actions.tabItem?.home ? qsTr("Return to pinned page") : qsTr("Close tab")
            onTriggered: win.requestClose(actions.tabItem)
        }
    }

    SpaceOptions { id: options; browser: win }
    Confirmation {
        id: crossMove
        actionLabel: qsTr("Move tab")
        property var commit: null
        title: qsTr("Move to another profile?")
        message: qsTr("The address will reopen with different sign-ins. Unsaved edits will be lost.")
        onAccepted: if (commit) commit()
        onClosed: commit = null
    }
    SurfaceDialog {
        id: iconDialog
        title: qsTr("Space icon")
        anchors.centerIn: parent
        modal: true
        Grid {
            columns: 4
            Repeater {
                model: win.symbols
                delegate: ToolButton {
                    required property string modelData
                    text: modelData
                    font.pixelSize: 23
                    onClicked: {
                        const icons = win.spaces.map((_, i) => win.spaceIcon(i))
                        icons[win.space] = modelData
                        win.spaceIcons = icons
                        saveTimer.restart()
                        iconDialog.close()
                    }
                }
            }
        }
    }
    SurfaceDialog {
        id: deleteSpace
        actionLabel: qsTr("Delete space")
        anchors.centerIn: parent
        modal: true
        width: Math.min(win.width - 36, 440)
        title: qsTr("Delete this space?")
        standardButtons: Dialog.Yes | Dialog.Cancel
        contentItem: Label {
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: qsTr("Close all tabs in %1, including pins, and move their addresses and archive to %2. Restoring them will use that space’s profile. Unsaved changes and routing rules will be lost.").arg(win.spaces[win.space] || "").arg(win.spaces[win.space > 0 ? win.space - 1 : 1] || "")
        }
        onAccepted: win.removeSpace(win.space)
    }
    SurfaceMenu {
        id: spaceMenu
        ActionRow { text: qsTr("Route external links…"); onTriggered: routeEditor.open() }
        ActionRow { text: qsTr("Clear Today…"); onTriggered: batch.start(-1, false) }
        ActionRow { text: qsTr("Reset pinned tabs…"); onTriggered: batch.start(-1, true) }
        ActionRow { text: qsTr("Space settings and profiles…"); onTriggered: options.open() }
        ActionRow { text: qsTr("Change space icon…"); onTriggered: iconDialog.open() }
        ActionRow { text: qsTr("Collapse all folders"); onTriggered: win.foldAll(true) }
        ActionRow { text: qsTr("Expand all folders"); onTriggered: win.foldAll(false) }
        ActionDivider {}
        ActionRow { text: qsTr("New space…"); onTriggered: naming.start(null) }
        ActionRow { text: qsTr("Rename space…"); onTriggered: naming.start(null, win.space) }
        ActionRow {
            text: qsTr("Merge space…")
            enabled: win.spaces.length > 1
            onTriggered: mergeDialog.open()
        }
        ActionRow {
            text: qsTr("Delete space…")
            enabled: win.spaces.length > 1
            onTriggered: deleteSpace.open()
        }
    }
    MouseArea {
        z: 10
        visible: dockArea.visible
        x: win.sidebarRight ? dockArea.x - width : dockArea.x + dockArea.width
        width: 8; height: parent.height
        cursorShape: Qt.SizeHorCursor
        property real start
        onPressed: mouse => start = mouse.x
        onPositionChanged: mouse => {
            if (pressed) win.sidebarWidth = session.sidebarWidth(Math.min(win.width - (win.split && !win.stacked ? 636 : 382), win.sidebarRight ? win.width - x - mouse.x + start - 1 : x + mouse.x - start + 7))
        }
        onReleased: saveTimer.restart()
        onDoubleClicked: { win.sidebarWidth = 260; saveTimer.restart() }
    }
    Rectangle {
        id: floatingBar
        objectName: "floatingSidebar"
        property bool revealed: false
        visible: revealed && !dockArea.visible && !win.cinema
        color: win.desktopColors ? theme.background : win.tint[1]
        radius: 12
        z: 12
        width: Math.min(win.sidebarWidth, win.width - 22)
        height: parent.height
        x: win.sidebarRight ? parent.width - width : 0
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: event => event.accepted = true }
        HoverHandler { id: floatingHover }
        Timer {
            running: floatingBar.revealed && !edgeHover.hovered && !floatingHover.hovered
            interval: 400
            onTriggered: floatingBar.revealed = false
        }
        onVisibleChanged: if (!visible) revealed = false
    }
    Item {
        visible: !win.cinema && !dockArea.visible
        z: 13
        width: 5
        height: parent.height
        x: win.sidebarRight ? parent.width - width : 0
        HoverHandler { id: edgeHover }
        Timer {
            interval: 120
            running: edgeHover.hovered && !floatingBar.visible && !dockArea.visible
            onTriggered: floatingBar.revealed = true
        }
    }
    background: Rectangle {
        gradient: Gradient {
            GradientStop { position: 0; color: win.desktopColors ? theme.background : win.tint[1] }
            GradientStop { position: 1; color: win.desktopColors ? Qt.tint(theme.background, Qt.alpha(theme.cyberpunk ? theme.colors.magenta : theme.accent, 0.09)) : win.tint[2] }
        }
    }
    RowLayout {
        anchors.fill: parent
        layoutDirection: win.sidebarRight ? Qt.RightToLeft : Qt.LeftToRight
        anchors.margins: win.cinema ? 0 : 9
        spacing: win.cinema ? 0 : 8
        Item {
            id: dockArea
            visible: !win.cinema && win.sidebar && (!win.split || win.stacked || win.width >= 850)
            Layout.preferredWidth: Math.min(win.sidebarWidth, win.width - (win.split && !win.stacked ? 636 : 382)) - 16
            Layout.maximumWidth: Layout.preferredWidth
            Layout.minimumWidth: 148
            Layout.fillHeight: true
        }
        ColumnLayout {
            id: sidebarColumn
            parent: dockArea.visible ? dockArea : floatingBar
            anchors.fill: parent
            anchors.margins: dockArea.visible ? 0 : 9
            spacing: 5
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                Layout.maximumHeight: 30
                spacing: 8
                Item { implicitWidth: 1 }
                Repeater {
                    model: [qsTr("Close window"), qsTr("Minimize"), qsTr("Maximize")]
                    delegate: AbstractButton {
                        required property int index
                        required property string modelData
                        implicitWidth: 13
                        implicitHeight: 13
                        Accessible.name: modelData
                        background: Rectangle {
                            radius: 7
                            color: ["#ff605c","#ffbd44","#00ca4e"][parent.index]
                            border.color: "#17000000"
                        }
                        contentItem: Text {
                            text: ["×","−","+"][parent.index]
                            opacity: parent.hovered ? 0.8 : 0
                            font.pixelSize: 10
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: {
                            if (!index) win.close()
                            else if (index === 1) win.showMinimized()
                            else if (win.visibility === Window.Maximized) win.showNormal()
                            else win.showMaximized()
                        }
                    }
                }
                Item { Layout.fillWidth: true; Layout.fillHeight: true; DragHandler { onActiveChanged: if (active) win.startSystemMove() } }
                Text { visible: privateMode; text: qsTr("Private"); color: win.ink; font.bold: true }
                IconButton { glyph: "controls"; hint: qsTr("Browser menu"); ink: win.ink; opacity: 0.65; onClicked: mainMenu.popup(this, 0, height) }
            }
            ListView {
                id: list
                objectName: "sidebarList"
                property var dropTab: null
                property string dropFolder: ""
                property int dropSpace: -1
                property bool dropPair: false
                function resetDrop() { dropPair = false; dropTab = null; dropFolder = ""; dropSpace = -1 }
                property bool dropAfter: false
                Layout.preferredHeight: 500
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: win.metric.spacing
                boundsBehavior: Flickable.StopAtBounds
                model: visibleRows
                ScrollBar.vertical: ScrollBar { width: 5 }
                header: Column {
                    width: list.width
                    spacing: 7
                    Item {
                        id: grid
                        width: parent.width
                        height: session.favoriteFrame(win.favorites.length, width, 0).gridHeight
                        Repeater {
                            model: win.favorites
                            delegate: Rectangle {
                                id: tile
                                required property int index
                                required property var modelData
                                readonly property var frame: session.favoriteFrame(win.favorites.length, grid.width, index)
                                x: Math.round(frame.x); y: Math.round(frame.y)
                                width: Math.round(frame.x + frame.width) - x
                                height: Math.round(frame.height)
                                antialiasing: true
                                border.color: Qt.alpha(win.ink, tileHover.hovered ? 0.17 : 0.055)
                                radius: win.metric.corner
                                color: modelData.id === win.selectedId ? (win.desktopColors ? Qt.alpha(win.ink, 0.2) : "#baffffff")
                                     : Qt.alpha(win.ink, tileHover.hovered ? 0.13 : 0.055)
                                SiteMark { tab: tile.modelData; anchors.centerIn: parent; width: 24; height: 24 }
                                HoverHandler { id: tileHover }
                                SurfaceHint { visible: tileHover.hovered; text: win.caption(tile.modelData) }
                                Accessible.name: win.caption(modelData)
                                Accessible.role: Accessible.Button
                                TapHandler { onTapped: win.selectTab(tile.modelData.id) }
                                TapHandler { acceptedButtons: Qt.RightButton; onTapped: win.tabMenu(tile.modelData, tile) }
                            }
                        }
                    }
                    RowLayout {
                        width: list.width
                        height: 33
                        spacing: 8
                        Text {
                            leftPadding: 9
                            text: win.spaceIcon(win.space)
                            font.pixelSize: 14
                        }
                        Text {
                            text: win.spaces[win.space] || ""
                            textFormat: Text.PlainText
                            color: win.ink
                            opacity: 0.86
                            font.family: win.font.family
                            renderType: Text.NativeRendering
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            TapHandler { onTapped: spaceMenu.popup() }
                        }
                        ToolButton {
                            text: "⋯"
                            padding: 0
                            implicitWidth: 30
                            palette.buttonText: win.ink
                            Accessible.name: qsTr("Space actions")
                            onClicked: spaceMenu.popup()
                        }
                    }
                }
                delegate: Rectangle {
                    id: row
                    required property int index
                    required property int rowRevision
                    readonly property var modelData: win.rows[index] || ({})
                    readonly property var tab: modelData.tab
                    width: list.width
                    height: modelData.divider ? 19 : win.metric.height
                    radius: win.metric.corner
                    color: modelData.divider ? "transparent" : win.marked.includes(tab?.id) ? Qt.alpha(theme.accent, 0.31) : tab?.id === win.selectedId
                        ? (theme.cyberpunk ? theme.colors.selection : win.desktopColors ? Qt.alpha(win.ink, 0.18) : "#bcffffff")
                        : rowHover.hovered ? Qt.alpha(win.ink, 0.07) : "transparent"
                    antialiasing: true
                    Rectangle {
                        visible: theme.cyberpunk && row.tab?.id === win.selectedId
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: 3
                        height: Math.round(parent.height * 0.5)
                        radius: 1.5
                        color: theme.accent
                    }
                    HoverHandler { id: rowHover }
                    SurfaceHint {
                        visible: rowHover.hovered && !!row.tab && row.tab.url !== "about:blank"
                        delay: 750
                        text: { row.rowRevision; return row.tab ? win.caption(row.tab) + "\n" + session.siteName(row.tab.url) : "" }
                    }
                    Rectangle {
                        visible: !!row.modelData.divider
                        anchors.centerIn: parent
                        width: parent.width - 20
                        height: 1
                        color: Qt.alpha(win.ink, 0.12)
                    }
                    Rectangle {
                        visible: (!!row.tab && list.dropTab === row.tab) || (!!row.modelData.folder && list.dropFolder === row.modelData.folder)
                        width: row.width
                        height: 3
                        radius: 1.5
                        color: theme.accent
                        y: list.dropAfter ? row.height - height : 0
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        property var sourceTab: null
                        property real startX: 0
                        property real startY: 0
                        property bool dragging: false
                        preventStealing: !!row.tab
                        onPressed: event => {
                            dragging = false
                            startX = event.x
                            startY = event.y
                            sourceTab = event.button === Qt.LeftButton ? row.tab : null
                        }
                        onPositionChanged: event => updateDrop(event)
                        function updateDrop(event) {
                            if (!sourceTab) return
                            if (!dragging && Math.hypot(event.x - startX, event.y - startY) < Qt.styleHints.startDragDistance) return
                            dragging = true
                            const p = mapToItem(list.contentItem, event.x, event.y)
                            const inside = list.contains(mapToItem(list, event.x, event.y))
                            list.dropPair = !inside && host.contains(mapToItem(host, event.x, event.y)) &&
                                sourceTab.id !== win.selectedId && !win.pages[sourceTab.id]?.companion
                            const index = inside ? list.indexAt(p.x, p.y) : -1
                            const target = win.rows[index]?.tab
                            const dock = mapToItem(spaceDock, event.x, event.y)
                            list.dropSpace = spaceDock.contains(dock) ?
                                spaceDock.indexAt(dock.x + spaceDock.contentX, dock.y + spaceDock.contentY) : -1
                            list.dropFolder = win.rows[index]?.folder || ""
                            list.dropAfter = index > row.index
                            list.dropTab = win.sameSection(sourceTab, target) ? target : null
                        }
                        onCanceled: { sourceTab = null; list.resetDrop() }
                        onReleased: event => {
                            updateDrop(event)
                            const target = list.dropTab
                            const source = sourceTab
                            sourceTab = null
                            const folder = list.dropFolder
                            const dest = list.dropSpace
                            const overPage = list.dropPair
                            list.resetDrop()
                            if (!dragging || !source) return
                            if (dest >= 0) win.sendToSpace(source, dest)
                            else if (folder) win.organize(win.selection(source), win.space, folder)
                            else if (target) win.reorderTabs(source, target)
                            else if (overPage) win.pairTab(source)
                        }
                        onClicked: event => {
                            if (dragging) return
                            if (row.modelData.folder) {
                                if (event.button === Qt.RightButton) {
                                    folderActions.folder = row.modelData.folder
                                    folderActions.popup()
                                    return
                                }
                                const key = win.space + "/" + row.modelData.folder
                                win.folded = Object.assign({}, win.folded, {[key]: !win.folded[key]})
                            } else if (row.tab) {
                                if (event.button === Qt.RightButton) win.tabMenu(row.tab, row)
                                else if (event.button === Qt.MiddleButton) win.requestClose(row.tab)
                                else if (event.modifiers & Qt.ControlModifier) win.markTab(row.tab)
                                else { win.marked = []; win.selectTab(row.tab.id) }
                            }
                        }
                    }
                    RowLayout {
                        visible: !row.modelData.divider
                        anchors.fill: parent
                        anchors.leftMargin: 9 + Math.min(5, row.modelData.depth || 0) * 14
                        anchors.rightMargin: 5
                        spacing: 10
                        Loader {
                            active: !!row.tab
                            visible: active
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
                            sourceComponent: SiteMark { tab: row.tab }
                        }
                        IconButton {
                            visible: !!row.modelData.folder
                            glyph: "folder"; ink: win.ink; hint: ""
                            padding: 0
                            implicitWidth: 17
                            opacity: win.folded[win.space + "/" + row.modelData.folder] ? 0.5 : 1
                            enabled: false
                        }
                        Text {
                            Layout.fillWidth: true
                            font.family: win.font.family
                            renderType: Text.NativeRendering
                            font.pixelSize: win.metric.text
                            font.weight: row.modelData.folder ? Font.DemiBold : row.tab?.id === win.selectedId ? Font.Medium : Font.Normal
                            text: { row.rowRevision; return row.tab ? (row.tab.sleep ? "☾  " : "") + (row.tab.muted ? "🔇  " : "") + win.caption(row.tab) : row.modelData.folder?.split("/").pop().trim() || row.modelData.folder || "" }
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: win.ink
                        }
                        ToolButton {
                            visible: rowHover.hovered && !!row.tab
                            text: "⋯"
                            padding: 0
                            implicitWidth: 22
                            palette.buttonText: win.ink
                            Accessible.name: qsTr("Tab actions")
                            onClicked: win.tabMenu(row.tab, this)
                        }
                        IconButton {
                            visible: rowHover.hovered && !!row.tab && !row.tab.home
                            glyph: "close"; ink: win.ink; hint: qsTr("Close tab")
                            implicitWidth: 22
                            onClicked: win.requestClose(row.tab)
                        }
                    }
                }
                footer: AbstractButton {
                    visible: win.current?.url !== "about:blank"
                    width: list.width
                    height: win.metric.height
                    onClicked: win.openCommand()
                    contentItem: Text {
                        color: win.ink
                        opacity: parent.hovered ? 0.9 : 0.55
                        verticalAlignment: Text.AlignVCenter
                        font.family: win.font.family
                        renderType: Text.NativeRendering
                        font.pixelSize: win.metric.text
                        leftPadding: 35
                        text: qsTr("New tab")
                        IconButton {
                            anchors.verticalCenter: parent.verticalCenter
                            x: 2; glyph: "plus"; ink: win.ink; hint: ""; enabled: false; opacity: 1
                        }
                    }
                }
            }
            SessionBanner { id: sessionBanner; browser: win; Layout.fillWidth: true }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Qt.alpha(win.ink, 0.09) }
            RowLayout {
                spacing: 1
                IconButton {
                    glyph: "library"; hint: qsTr("Library"); ink: win.ink
                    onClicked: toolsMenu.popup(this, 0, -toolsMenu.implicitHeight)
                    SurfaceMenu {
                        id: toolsMenu
                        ActionRow { text: qsTr("History"); onTriggered: library.showSection(0) }
                        ActionRow { text: qsTr("Archive"); onTriggered: library.showSection(1) }
                        ActionRow { text: qsTr("Downloads"); onTriggered: downloads.open() }
                        ActionRow { text: qsTr("Settings"); onTriggered: preferences.open() }
                        ActionRow { text: qsTr("New private window"); onTriggered: session.openPrivateWindow() }
                    }
                }
                Item {
                    Layout.fillWidth: true
                    implicitHeight: 34
                    ListView {
                        id: spaceDock
                        anchors.centerIn: parent
                        height: 34
                        width: Math.min(parent.width, count * 34)
                        clip: true
                        orientation: ListView.Horizontal
                        model: win.spaces
                        currentIndex: win.space
                        delegate: AbstractButton {
                            required property int index
                            required property string modelData
                            width: 34; height: 34
                            SurfaceHint { visible: parent.hovered; text: parent.modelData }
                            Accessible.name: modelData
                            objectName: "spaceButton" + index
                            // Keep keyboard navigation without committing the
                            // address editor's focus loss on a drag press.
                            focusPolicy: Qt.TabFocus
                            onClicked: win.switchSpace(index)
                            DragHandler {
                                id: reorder
                                target: null
                                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                                yAxis.enabled: false
                                onActiveChanged: if (!active) {
                                    const pos = spaceDock.contentItem.mapFromItem(parent, centroid.position)
                                    const dest = spaceDock.indexAt(pos.x, 17)
                                    if (dest >= 0 && dest !== parent.index) win.reorderSpace(parent.index, dest)
                                }
                            }
                            background: Rectangle {
                                radius: 8
                                color: list.dropSpace === parent.index ? Qt.alpha(theme.accent, 0.42) : reorder.active ? Qt.alpha(win.ink, 0.16) : "transparent"
                            }
                            contentItem: Text {
                                text: win.spaceIcon(parent.index)
                                font.pixelSize: 16
                                opacity: parent.index === win.space || parent.hovered ? 1 : 0.37
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }
                IconButton {
                    glyph: "plus"; hint: qsTr("New tab, space or window"); ink: win.ink
                    onClicked: createMenu.popup(this, width - createMenu.implicitWidth, -createMenu.implicitHeight)
                    SurfaceMenu {
                        id: createMenu
                        ActionRow { text: qsTr("New Tab"); onTriggered: win.openCommand() }
                        ActionRow { text: qsTr("New Space…"); onTriggered: naming.start(null) }
                        ActionRow { text: qsTr("New Private Window"); onTriggered: session.openPrivateWindow() }
                    }
                }
            }
        }
        Item {
            id: panes
            Layout.fillWidth: true
            Layout.fillHeight: true
            readonly property bool both: win.split && !win.cinema
            readonly property real extent: (win.stacked ? height : width) - 8
            readonly property real minimum: Math.min(extent / 2, win.stacked ? 150 : 290)
            readonly property real first: Math.round(Math.min(extent - minimum, Math.max(minimum, win.splitRatio * extent)))
            Item {
                id: host
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 12
                    z: 10
                    visible: list.dropPair
                    color: Qt.alpha(theme.accent, 0.13)
                    border.color: theme.accent
                    border.width: 2
                    radius: 14
                    Label {
                        anchors.centerIn: parent
                        text: qsTr("Drop to split")
                        color: theme.foreground
                        font.bold: true
                        padding: 14
                        background: SurfaceFrame {}
                    }
                }
                visible: win.cinema !== win.secondaryPane
                width: panes.both && !win.stacked ? panes.first : parent.width
                height: panes.both && win.stacked ? panes.first : parent.height
            }
            MouseArea {
                id: divider
                objectName: "splitDivider"
                visible: panes.both
                x: win.stacked ? 0 : host.width
                y: win.stacked ? host.height : 0
                width: win.stacked ? parent.width : 8
                height: win.stacked ? 8 : parent.height
                hoverEnabled: true
                cursorShape: win.stacked ? Qt.SplitVCursor : Qt.SplitHCursor
                SurfaceHint { visible: divider.containsMouse && !divider.pressed; text: qsTr("Drag to resize · Double-click to flip") }
                onPositionChanged: mouse => {
                    if (!pressed) return
                    const pos = mapToItem(panes, mouse.x, mouse.y)
                    win.splitRatio = Math.max(0.2, Math.min(0.8, ((win.stacked ? pos.y : pos.x) - 4) / panes.extent))
                }
                onReleased: saveTimer.restart()
                onDoubleClicked: win.flipSplit()
                Rectangle {
                    anchors.centerIn: parent
                    width: win.stacked ? 36 : 3
                    height: win.stacked ? 3 : 36
                    radius: 2
                    color: Qt.alpha(win.ink, divider.containsMouse ? 0.55 : 0.2)
                }
            }
            Item {
                id: pairHost
                visible: !!win.paired && (!win.cinema || win.cinema === win.paired)
                x: right.x; y: right.y
                width: right.width; height: right.height
            }
            BrowserPane {
                onPdfFinished: (path, ok) => win.pdfFinished(path, ok)
                id: right
                objectName: "right"
                onFullscreenChangedByPage: enabled => win.fullscreen(right, enabled)
                visible: !win.paired && win.split && (!win.cinema || win.cinema === right)
                desktopColors: win.desktopColors
                boosts: win.boosts
                toolbarColor: win.tint[3]
                splitMode: win.split
                onToggleSidebar: { win.sidebar = !win.sidebar; saveTimer.restart() }
                onToggleSplit: win.toggleSplit()
                paneProfile: rightProfile
                searchEngine: win.engineIndex
                selected: win.activePane === right
                onActivated: if (visible) win.activePane = right
                view.settings.focusOnNavigationEnabled: false
                onOpenLink: request => {
                    if (/^https?:/i.test(request.requestedUrl.toString()))
                        navigate(request.requestedUrl)
                }
                x: panes.both && !win.stacked ? host.width + 8 : 0
                y: panes.both && win.stacked ? host.height + 8 : 0
                width: panes.width - x
                height: panes.height - y
                Connections {
                    target: right.view
                    function onUrlChanged() { if (win.ready) saveTimer.restart() }
                }
            }
        }
    }

    SurfaceDialog {
        id: mergeDialog
        actionLabel: qsTr("Merge")
        property var source: null
        property var targets: []
        onAboutToShow: {
            source = win.spaceTarget(win.space)
            targets = win.spaces.map((_,i) => win.spaceTarget(i)).filter(t => t.key !== source.key)
            destinationSpace.currentIndex = targets.length ? 0 : -1
        }
        title: qsTr("Merge current space")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: ColumnLayout {
            Label {
                Layout.preferredWidth: 320
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: qsTr("Move all tabs and archive entries from %1 into the selected space, then remove %1. Moving to a different profile reloads these pages and loses unsaved edits.").arg(mergeDialog.source?.name || "")
            }
            ComboBox {
                id: destinationSpace
                Layout.fillWidth: true
                model: mergeDialog.targets
                textRole: "name"
            }
        }
        onAccepted: {
            const origin = source
            const destination = targets[destinationSpace.currentIndex]
            win.runWhenSaved(() => {
                const from = win.resolveTarget(origin)
                const to = win.resolveTarget(destination)
                return from === win.space && to >= 0 && win.mergeSpace(from, to).ok
            })
        }
    }
    SurfaceDialog {
        id: naming
        objectName: "naming"
        property var item
        property int renameIndex: -1
        function start(tab, rename = -1) {
            renameIndex = rename
            item = tab
            nameField.placeholderText = tab ? qsTr("Work/Research") : qsTr("Space name")
            nameField.text = tab ? tab.folder : (rename >= 0 ? win.spaces[rename] : "")
            open()
            nameField.forceActiveFocus()
        }
        anchors.centerIn: parent
        modal: true
        title: item ? qsTr("Folder name") : renameIndex >= 0 ? qsTr("Rename space") : qsTr("New space")
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: nameField; objectName: "nameField"; width: 280; onAccepted: naming.accept() }
        onAccepted: {
            let name = nameField.text.trim()
            if (item) {
                win.organize(win.selection(item), win.space, name)
            } else if (name && !win.spaces.includes(name)) {
                if (renameIndex >= 0) {
                    win.spaces = win.spaces.map((old, index) => index === renameIndex ? name : old)
                    win.changed()
                    return
                }
                win.spaces = win.spaces.concat([name])
                win.switchSpace(win.spaces.length - 1)
            }
        }
    }
    function copyMarkdown() {
        if (session.copyMarkdown(activePane.view.url, activePane.view.title)) notice.post(qsTr("Markdown copied"))
    }
    function copyQuote() {
        const pane = activePane
        const url = pane.view.url
        pane.readSelection(selection => {
            if (activePane === pane && selection && session.copyQuote(url, selection)) notice.post(qsTr("Quote copied"))
        })
    }
    function pasteAndGo() {
        const address = session.pastedAddress(engineIndex)
        if (address) activePane.submitAddress(address)
    }
    function suggestions(input) {
        const q = input.trim().toLowerCase()
        const found = []
        const match = text => text.toLowerCase().includes(q)
        if (q) {
            const commands = [
                [qsTr("Settings"), () => preferences.open()],
                [qsTr("Space Settings and Profiles"), () => options.open()],
                [qsTr("Paste and Go"), () => pasteAndGo()],
                [qsTr("Copy URL as Markdown"), () => copyMarkdown()],
                [qsTr("Copy URL as Quote"), () => copyQuote()],
                [qsTr("Find Selection"), () => activePane.findSelection()],
                [qsTr("Hard Reload"), () => activePane.view.reloadAndBypassCache()],
                [qsTr("Clear Today"), () => batch.start(-1, false)],
                [qsTr("Reset Pinned Tabs"), () => batch.start(-1, true)],
                [qsTr("Pause All Media"), () => pauseMedia()],
                [qsTr("Switch to Recent Tab"), () => recentTab()],
                [qsTr("Developer Tools"), () => activePane.toggleTools()],
                [qsTr("Save Page As"), () => chooseOutput("page")],
                [qsTr("Print to PDF"), () => chooseOutput("pdf")],
                [qsTr("Choose Download Folder"), () => chooseDownloads()],
                [qsTr("Clear Cookies and Cache"), () => { erase.profile = activePane.paneProfile; erase.open() }],
                [qsTr("Boost This Site"), () => editBoost()],
                [qsTr("Keyboard Shortcuts"), () => showShortcuts()],
                [qsTr("New shared window"), () => openShared()],
                [qsTr("New Little Window"), () => littleWindow()],
                [qsTr("Close Little Windows"), () => closeLittleWindows()],
                [qsTr("Air Traffic Control · Route External Links"), () => editRoutes()],
                [qsTr("Site Search Shortcuts"), () => editSearch()],
                [qsTr("Delete Space"), () => { if (spaces.length > 1) deleteSpace.open() }],
                [qsTr("Task Manager · Memory Saver and Power Saving"), () => showTasks()],
                [qsTr("Suspend Idle Tabs Now"), () => { showTasks(); if (adaptive.enabled) suspendIdle() }],
                [qsTr("Reader"), () => readPage()],
                [qsTr("Capture Region"), () => captureRegion()],
                [qsTr("New Space"), () => naming.start(null)],
                [qsTr("New Private Window"), () => session.openPrivateWindow()],
                [qsTr("Toggle Sidebar"), () => { sidebar = !sidebar; saveTimer.restart() }],
                [qsTr("Toggle Split View"), () => toggleSplit()],
                [qsTr("Flip Split Orientation"), () => { if (!split) toggleSplit(); flipSplit() }],
                [qsTr("Downloads"), () => downloads.open()],
                [qsTr("History"), () => library.showSection(0)],
                [qsTr("Archive"), () => library.showSection(1)],
                [qsTr("Restore Last Closed Tab"), () => restoreTab()],
                [qsTr("Duplicate Tab"), () => newTab(current.url)],
                [qsTr("Collapse All Folders"), () => foldAll(true)],
                [qsTr("Expand All Folders"), () => foldAll(false)]
            ]
            for (const [title, run] of commands)
                if (match(title)) found.push({glyph:"controls", title, run, kind:qsTr("Command")})
            spaces.forEach((title, i) => {
                if (match(title)) found.push({glyph:"folder", title, kind:qsTr("Space"), run:() => switchSpace(i)})
            })
        }
        // Only history suggestions need to suppress already-open URLs.
        const open = q && history.length ? new Set() : null
        for (const t of tabs) {
            if (open) open.add(t.url)
            if (match(caption(t)) || match(t.url) || (t.folder && match(t.folder)))
                found.push({tab:t, title:caption(t), kind:spaces[t.space], run:() => selectTab(t.id)})
        }
        if (open) for (const h of history)
            if ((h.account || 0) === profileId && !open.has(h.url) && (match(h.title) || match(h.url)))
                found.push({title:h.title || h.url, kind:qsTr("History"), run:() => newTab(h.url)})
        return found
    }
    Popup {
        id: command
        onOpened: query.forceActiveFocus()
        anchors.centerIn: parent
        width: Math.min(560, win.width - 60)
        modal: true
        focus: true
        padding: 10
        background: Rectangle {
            color: win.desktopColors ? Qt.tint(theme.background, Qt.alpha(win.ink, 0.055)) : "#fafafe"
            border.color: Qt.alpha(win.ink, 0.18)
            radius: 17
            antialiasing: true
            RectangularShadow {
                z: -1
                anchors.fill: parent
                radius: parent.radius
                blur: 36
                offset: Qt.vector2d(0, 10)
                color: "#66000000"
            }
        }
        ColumnLayout {
            width: command.availableWidth
            TextField {
                id: query
                property string scope: ""
                readonly property string offer: command.visible ?
                    session.siteSearch(scope || text, "", true, win.keywords, win.chatSearch) : ""
                Keys.onTabPressed: event => {
                    event.accepted = !scope && !!offer
                    if (event.accepted) { scope = text; clear() }
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Backspace && scope && !text) {
                        text = scope
                        scope = ""
                        event.accepted = true
                    }
                }
                font.family: win.font.family
                renderType: TextInput.NativeRendering
                font.pixelSize: 17
                color: win.ink
                placeholderTextColor: Qt.alpha(win.ink, 0.56)
                implicitHeight: 48
                leftPadding: 44
                rightPadding: 12
                background: Rectangle {
                    radius: 10
                    color: Qt.alpha(win.ink, 0.055)
                    border.color: query.activeFocus ? Qt.alpha(theme.cyberpunk ? theme.accent : win.ink, 0.45) : "transparent"
                    IconButton {
                        x: 7
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: "search"; hint: ""; enabled: false; opacity: 0.85
                        ink: theme.cyberpunk ? theme.accent : win.ink
                    }
                }
                objectName: "query"
                Layout.fillWidth: true
                placeholderText: qsTr("Search or enter an address")
                onAccepted: {
                    if (scope && !text.trim()) return
                    let target = scope ? session.siteSearch(scope, text, false, win.keywords, win.chatSearch)
                                       : session.destination(text || "about:blank", win.engineIndex)
                    if (target) {
                        command.close()
                        win.newTab(target)
                    }
                }
                Keys.onDownPressed: results.forceActiveFocus()
            }
            Label {
                Layout.fillWidth: true
                color: win.ink
                textFormat: Text.PlainText
                elide: Text.ElideRight
                visible: !!query.offer
                text: query.scope ? query.offer + qsTr(" · Backspace to exit when empty") : "Tab   " + query.offer
            }
            ListView {
                id: results
                Layout.fillWidth: true
                readonly property int rowHeight: 38
                implicitHeight: Math.min(rowHeight * Math.max(1, Math.min(7, Math.floor((win.height - 146) / rowHeight))), contentHeight)
                ScrollIndicator.vertical: ScrollIndicator {}
                clip: true
                model: command.visible && !query.scope ? win.suggestions(query.text) : []
                delegate: ItemDelegate {
                    required property var modelData
                    width: results.width
                    implicitHeight: results.rowHeight
                    horizontalPadding: 12
                    background: Rectangle {
                        color: parent.ListView.isCurrentItem && results.activeFocus
                            ? Qt.alpha(theme.cyberpunk ? theme.accent : win.ink, 0.15)
                            : Qt.alpha(win.ink, parent.hovered ? 0.08 : 0)
                        radius: 8
                    }
                    contentItem: RowLayout {
                        spacing: 11
                        Loader {
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            property var result: modelData
                            sourceComponent: result.tab ? resultSite : resultAction
                            Component { id: resultSite; SiteMark { tab: parent.result.tab } }
                            Component {
                                id: resultAction
                                IconButton {
                                    glyph: parent.result.glyph || "globe"
                                    ink: win.ink; hint: ""; padding: 0; enabled: false; opacity: 0.7
                                }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: modelData.title
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: win.ink
                            font.family: win.font.family
                            renderType: Text.NativeRendering
                            font.pixelSize: 14
                        }
                        Text {
                            Layout.maximumWidth: 150
                            text: modelData.kind
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: win.ink
                            font.family: win.font.family
                            renderType: Text.NativeRendering
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            opacity: 0.74
                        }
                    }
                    onClicked: {
                        const run = modelData.run
                        command.close()
                        run()
                    }
                }
                Keys.onReturnPressed: if (currentItem) currentItem.clicked()
                Keys.onUpPressed: event => {
                    if (currentIndex === 0) query.forceActiveFocus()
                    else event.accepted = false
                }
            }
        }
    }
}

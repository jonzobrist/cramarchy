import QtQuick
import QtWebEngine

// Adaptive mode releases renderers. Keep the WebEngineView for in-process
// navigation history and save a small restart record on the existing tab.
QtObject {
    id: saver
    required property var browser
    property int availableMiB: -1
    property int lastCount: 0
    property string status: ""
    property int ticket: 0
    property var pending: []
    property int outstanding: 0
    readonly property bool enabled: browser.saverMode === 3 && !privateMode
    onEnabledChanged: {
        ticket++
        if (deadline) deadline.stop()
        outstanding = 0
        pending = []
        if (enabled && browser.ready) sweep()
    }
    property Timer monitor: Timer {
        running: saver.enabled && saver.browser.ready
        interval: 10000
        repeat: true
        onTriggered: saver.sweep()
    }
    property Timer deadline: Timer {
        interval: 2000
        onTriggered: saver.commit()
    }
    function eligible(tab, pane) {
        if (!pane || browser.pages[tab.id] !== pane || tab.id === browser.selectedId ||
            tab.home || tab.favorite || pane.visible || pane.sleepProtected ||
            browser.downloadsBusy || browser.saveView === pane.view) return false
        const view = pane.view
        return !view.loading && !view.recentlyAudible && !!session.webOrigin(view.url) &&
            view.url.toString() === tab.url && !browser.keepHosts.includes(session.hostKey(view.url)) &&
            view.lifecycleState === WebEngineView.LifecycleState.Active &&
            view.recommendedState !== WebEngineView.LifecycleState.Active
    }
    function sweep(manual = false, now = Date.now(), memory = session.availableMemoryMiB(), targetId = undefined) {
        if (!enabled || !browser.ready || outstanding || browser.damaged) return
        availableMiB = memory
        const pressure = memory >= 0 && memory < 2048
        const severe = memory >= 0 && memory < 1024
        const delay = manual ? 0 : severe ? 10000 : pressure ? 30000 : 120000
        const limit = manual ? 12 : severe ? 6 : 3
        const recent = manual || severe ? 0 : pressure ? 1 : 3
        const pool = targetId === undefined ? browser.tabs : [browser.tabById.get(targetId)]
        const list = pool.filter(t => t && t.id !== browser.selectedId &&
            browser.pages[t.id] && !t.sleep && !t.home && !t.favorite)
            .sort((a,b) => b.visited - a.visited).slice(recent).reverse()
        const targets = list.filter(t => now - t.visited >= delay && eligible(t, browser.pages[t.id]) &&
            (manual || browser.pages[t.id].nextSleepProbe <= now)).slice(0,limit)
        lastCount = 0
        status = targets.length ? qsTr("Checking background pages…") : qsTr("No eligible background tabs")
        if (!targets.length) return
        const generation = ++ticket
        outstanding = targets.length
        deadline.restart()
        for (const tab of targets) {
            const pane = browser.pages[tab.id]
            // Defer rejected pages so a few long-lived drafts cannot starve the rest.
            pane.nextSleepProbe = Date.now() + 120000
            const document = pane.generation
            let completed = false
            const address = tab.url
            const visited = tab.visited
            pane.view.runJavaScript(`(() => {
                if (globalThis.__craEdited !== false || document.pictureInPictureElement ||
                    document.querySelector('[contenteditable]:not([contenteditable=false]),input[type=file]:valid[required]') ||
                    Array.from(document.querySelectorAll('textarea,input,select')).some(e =>
                        e.type === 'file' ? e.files.length : e.tagName === 'SELECT' ?
                        Array.from(e.options).some(o=>o.defaultSelected) && Array.from(e.options).some(o=>o.selected!==o.defaultSelected) :
                        e.value !== e.defaultValue || e.checked !== e.defaultChecked) ||
                    Array.from(document.querySelectorAll('video,audio')).some(e => !e.paused || e.srcObject)) return null;
                return [window.scrollX,window.scrollY];
            })()`, 1, pos => {
                if (ticket !== generation || completed) return
                completed = true
                if (pos && pos.length === 2 && Number.isFinite(pos[0]) && Number.isFinite(pos[1]))
                    pending.push({tab,pane,address,visited,pos,document})
                if (--outstanding === 0) commit()
            })
        }
        return true
    }
    function commit() {
        ticket++
        deadline.stop()
        outstanding = 0
        const entries = pending
        pending = []
        const candidates = entries.filter(e => enabled && browser.tabs.includes(e.tab) &&
            e.pane && e.pane.generation === e.document && e.tab.visited === e.visited && e.tab.url === e.address && eligible(e.tab,e.pane))
        const safe = candidates.filter(e => {
            const view = e.pane.view
            view.lifecycleState = WebEngineView.LifecycleState.Frozen
            if (view.recommendedState === WebEngineView.LifecycleState.Discarded) return true
            view.lifecycleState = WebEngineView.LifecycleState.Active
            return false
        })
        if (!safe.length) { status = qsTr("No eligible background tabs"); return }
        for (const e of safe) {
            e.tab.sleep = {x:e.pos[0], y:e.pos[1], zoom:e.pane.view.zoomFactor, profile:e.pane.accountId, url:e.address}
            browser.touchTab(e.tab)
        }
        // A single atomic checkpoint per batch. Never release on a failed save.
        if (!browser.save()) {
            for (const e of safe) {
                delete e.tab.sleep
                browser.touchTab(e.tab)
                e.pane.view.lifecycleState = WebEngineView.LifecycleState.Active
            }
            status = qsTr("Could not save session. Tabs kept open.")
            return
        }
        for (const e of safe) {
            e.pane.view.lifecycleState = WebEngineView.LifecycleState.Discarded
            if (e.pane.view.lifecycleState === WebEngineView.LifecycleState.Discarded) {
                e.pane.nextSleepProbe = 0
                lastCount++
            }
            else {
                delete e.tab.sleep
                browser.touchTab(e.tab)
                e.pane.view.lifecycleState = WebEngineView.LifecycleState.Active
            }
        }
        status = qsTr("Suspended %1 background tabs").arg(lastCount)
    }
}

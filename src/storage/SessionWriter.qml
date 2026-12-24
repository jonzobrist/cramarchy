import QtQuick

QtObject {
    id: writer
    required property var browser
    property bool allTabs: true
    property bool archiveDirty: true
    property bool historyDirty: true
    property var updates: new Map()
    property var events: Connections {
        target: writer.browser
        function onTabsChanged() { writer.allTabs = true }
        function onHistoryChanged() { writer.historyDirty = true }
        function onArchiveChanged() { writer.archiveDirty = true }
    }
    property var failure: Connections {
        target: session
        function onWriteFailed() {
            writer.browser.deferredCommands = []
            writer.browser.saveFailed = true
            writer.invalidate()
        }
    }
    function invalidate() {
        allTabs = true
        archiveDirty = true
        historyDirty = true
    }
    function touch(tab) { if (tab) updates.set(tab.id, tab) }
    function metadata(change = {}) {
        const w = browser
        const state = Object.assign({
            spaceKeys:w.spaceKeys, profileKeys:w.profileKeys,
            version:1, tabOwnershipVersion:1, historyOwnershipVersion:1, spaces:w.spaces, space:w.space, profiles:w.profiles, profileIds:w.profileIds,
            engines:w.engines, palettes:w.palettes, downloadFolders:w.downloadFolders, boosts:w.boosts,
            routes:w.routes, providers:w.providers, chatSearch:w.chatSearch, saverMode:w.saverMode,
            keepHosts:w.keepHosts, quickLinks:w.quickLinks, littleMinutes:w.littleMinutes,
            nextId:w.nextId, selectedId:w.selectedId, split:w.split, pairedTabId:w.paired?.tabId || 0, stacked:w.stacked, splitRatio:w.splitRatio,
            searchEngine:w.searchEngine, archiveHours:w.archiveHours, resetPins:w.resetPins, sidebar:w.sidebar,
            sidebarWidth:w.sidebarWidth, skin:w.skin, desktopColors:w.desktopColors, sidebarRight:w.sidebarRight,
            spaceIcons:w.spaceIcons, secondary:w.secondaryAddress
        }, change)
        // Compute from the proposed transaction, including simultaneous
        // profile creation, space deletion and reorder. Keep the legacy mirror.
        const ids = state.profileIds
        state.profileIds = state.spaceKeys.map((_, i) => ids[i] ?? 0)
        state.profileOwnership = {
            version: 1,
            storageKeys: state.profileKeys,
            links: state.spaceKeys.map((key, i) => [key, state.profileKeys[state.profileIds[i]]])
        }
        return state
    }
    function exportJson(state, tabs, archive, history) {
        // Derive both mirrors from the proposed order, never the previous window.
        const keyed = t => Object.assign({}, t, {spaceKey:state.spaceKeys[t.space]})
        const visits = history.map(h => Object.assign({}, h, {profileKey:state.profileKeys[h.account ?? 0]}))
        return JSON.stringify(Object.assign(state, {tabs:tabs.map(keyed), archive:archive.map(keyed), history:visits}))
    }
    function snapshot() {
        return exportJson(metadata(), browser.tabs, browser.archive, browser.history)
    }
    function checkpoint(change, clear = false, archiveEdit = null, move = null) {
        const state = metadata(change)
        const tabs = state.tabs ?? browser.tabs
        const archive = state.archive ?? browser.archive
        const history = state.history ?? browser.history
        delete state.tabs
        delete state.archive
        delete state.history
        // A delta is valid only against the last committed archive. Dirty
        // state, recovery and the first save always send a complete snapshot.
        const edit = archiveEdit && !archiveDirty && session.sqlite ?
            JSON.stringify(Object.assign({count:browser.archive.length}, archiveEdit)) : ""
        // A simple move preserves membership and order. Include any unsaved
        // role edits, overriding the old copy of the moved tab by ID.
        let delta = ""
        if (move && session.sqlite && !allTabs && !archiveDirty && !edit) {
            const pending = new Map(updates)
            pending.set(move.item.id, move.item)
            delta = JSON.stringify(Array.from(pending.values()))
        }
        const ok = session.sqlite ?
            session.persist(JSON.stringify(state), delta ? "" : JSON.stringify(tabs),
                            !edit && (archiveDirty || change.archive !== undefined) ? JSON.stringify(archive) : "",
                            historyDirty || change.history !== undefined ? JSON.stringify(history) : "",
                            delta, true, clear, edit, delta ? move.item.id : 0, delta ? move.from : "") :
            session.save(exportJson(state, tabs, archive, history), clear)
        if (ok) {
            updates.clear()
            allTabs = archiveDirty = historyDirty = false
        } else invalidate()
        return ok
    }
    // Publishing a successful checkpoint emits the same change signals
    // as an unsaved edit. Only acknowledge the exact arrays we just wrote.
    // Keep incremental touches made while applying the command.
    function published(change) {
        if (change.tabs === browser.tabs) allTabs = false
        if (change.archive === browser.archive) archiveDirty = false
        if (change.history === browser.history) historyDirty = false
    }
    function write(wait) {
        if (!session.sqlite) {
            updates.clear()
            return session.save(snapshot())
        }
        const ok = session.persist(JSON.stringify(metadata()), allTabs ? JSON.stringify(browser.tabs) : "",
            archiveDirty ? JSON.stringify(browser.archive) : "", historyDirty ? JSON.stringify(browser.history) : "",
            !allTabs && updates.size ? JSON.stringify(Array.from(updates.values())) : "", wait)
        if (ok) {
            updates.clear()
            allTabs = false
            archiveDirty = false
            historyDirty = false
        } else invalidate()
        return ok
    }
}

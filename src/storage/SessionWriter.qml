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
    function metadata() {
        const w = browser
        return {
            spaceKeys:w.spaceKeys, profileKeys:w.profileKeys,
            version:1, spaces:w.spaces, space:w.space, profiles:w.profiles, profileIds:w.profileIds,
            engines:w.engines, palettes:w.palettes, downloadFolders:w.downloadFolders, boosts:w.boosts,
            routes:w.routes, providers:w.providers, chatSearch:w.chatSearch, saverMode:w.saverMode,
            keepHosts:w.keepHosts, quickLinks:w.quickLinks, littleMinutes:w.littleMinutes,
            nextId:w.nextId, selectedId:w.selectedId, split:w.split, stacked:w.stacked, splitRatio:w.splitRatio,
            searchEngine:w.searchEngine, archiveHours:w.archiveHours, resetPins:w.resetPins, sidebar:w.sidebar,
            sidebarWidth:w.sidebarWidth, desktopColors:w.desktopColors, sidebarRight:w.sidebarRight,
            spaceIcons:w.spaceIcons, secondary:w.secondaryAddress
        }
    }
    function snapshot() {
        return JSON.stringify(Object.assign(metadata(), {tabs:browser.tabs, archive:browser.archive, history:browser.history}))
    }
    function checkpoint(change) {
        const state = Object.assign(metadata(), change)
        const tabs = state.tabs ?? browser.tabs
        const archive = state.archive ?? browser.archive
        const history = state.history ?? browser.history
        delete state.tabs
        delete state.archive
        delete state.history
        const ok = session.sqlite ?
            session.persist(JSON.stringify(state), JSON.stringify(tabs),
                            archiveDirty || change.archive !== undefined ? JSON.stringify(archive) : "",
                            historyDirty || change.history !== undefined ? JSON.stringify(history) : "",
                            "", true) :
            session.save(JSON.stringify(Object.assign(state, {tabs, archive, history})))
        if (ok) updates.clear()
        else invalidate()
        return ok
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

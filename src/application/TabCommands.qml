import QtQuick

// The browser negotiates beforeunload before requesting an archive. Persist
// the new selection and both collections before releasing the old view.
QtObject {
    id: controller
    required property var browser
    property var actions: Connections {
        target: commands
        function onArchiveRequested(id) { controller.archive(id) }
        function onRestoreRequested(id) { controller.restore(id) }
    }
    function checkpoint() {
        return {tabs:browser.tabs, archive:browser.archive, selected:browser.selectedId, next:browser.nextId}
    }
    function commit(previous) {
        if (privateMode || browser.save()) return true
        for (const item of browser.tabs)
            if (!previous.tabs.some(t => t.id === item.id)) browser.releasePage(item)
        browser.archive = previous.archive
        browser.tabs = previous.tabs
        browser.nextId = previous.next
        browser.selectTab(previous.selected)
        return false
    }
    function archive(id) {
        const t = browser.tabById.get(id)
        if (!t || t.home) return
        const previous = checkpoint()
        if (t.url !== "about:blank") browser.archive = [t].concat(browser.archive).slice(0, session.archiveLimit)
        browser.tabs = browser.tabs.filter(item => item.id !== t.id)
        if (browser.selectedId === t.id) browser.switchSpace(browser.space)
        if (commit(previous)) browser.releasePage(t)
    }
    function restore(id) {
        const t = browser.archive.find(item => item.id === id)
        if (!t || browser.tabById.has(t.id)) return
        const previous = checkpoint()
        browser.archive = browser.archive.filter(item => item.id !== t.id)
        browser.tabs = browser.tabs.concat([t])
        browser.selectTab(t.id)
        commit(previous)
    }
}

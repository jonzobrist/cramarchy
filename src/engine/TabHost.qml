import QtQuick
import QtWebEngine

// The host owns regular tab views. Peek keeps ownership until promotion.
QtObject {
    id: host
    required property var browser
    required property Component factory
    required property Item container
    readonly property var pages: ({})
    readonly property var closing: new Map()
    signal closeFinished(int id, string outcome)

    function owns(page) {
        if (!page || pages[page.tabId] !== page) return false
        const tab = browser.tabById.get(page.tabId)
        return !!tab && page.accountId === (browser.profileIds[tab.space] || 0) &&
               page.ownerSpaceKey === browser.spaceKeys[tab.space]
    }
    function attach(page, id) {
        page.parent = container
        page.tabId = id
        page.ownerSpaceKey = browser.spaceKeys[browser.tabById.get(id).space]
        pages[id] = page
    }
    // Called only after publication of a committed structural edit. A
    // same-account move keeps the renderer, but cancels old callbacks.
    function reconcile() {
        for (const page of Object.values(pages)) {
            const tab = browser.tabById.get(page.tabId)
            if (!tab || page.accountId !== (browser.profileIds[tab.space] || 0)) {
                release(page.tabId)
            } else if (page.ownerSpaceKey !== browser.spaceKeys[tab.space]) {
                page.cancelOperations()
                page.ownerSpaceKey = browser.spaceKeys[tab.space]
            }
        }
    }
    function activate(tab, account, point) {
        let page = pages[tab.id]
        if (page && (page.accountId !== account || !owns(page))) {
            release(tab.id)
            page = null
        }
        if (page) {
            if (point) page.resumePoint = point
            page.view.lifecycleState = WebEngineView.LifecycleState.Active
            return page
        }
        page = factory.createObject(container, {tabId:tab.id, accountId:account})
        if (!page) return null
        attach(page, tab.id)
        if (point) {
            page.resumePoint = point
            page.view.zoomFactor = point.zoom
        }
        page.view.audioMuted = tab.muted === true
        page.view.url = browser.safeUrl(tab.url)
        return page
    }
    function requestClose(id) {
        const page = pages[id]
        if (!owns(page) || closing.has(id)) return false
        const generation = page.generation
        const complete = (reason) => {
            if (closing.get(id) !== complete) return
            closing.delete(id)
            let outcome = reason
            if (reason === "accepted") {
                const tab = browser.tabById.get(id)
                if (!owns(page) || page.generation !== generation || tab.home) outcome = "cancelled"
                else {
                    const result = browser.closeTab(tab)
                    outcome = result?.ok ? "closed" : (result?.error || "cancelled")
                }
            }
            closeFinished(id, outcome)
        }
        closing.set(id, complete)
        page.askToClose(complete)
        return true
    }
    function release(id) {
        const page = pages[id]
        if (!page) return
        if (browser.paired === page) browser.unpair()
        if (page.companion) page.companion.detach()
        delete pages[id]
        page.cancelOperations()
        if (browser.cinema === page) browser.fullscreen(page, false)
        page.visible = false
        page.destroy()
    }
}

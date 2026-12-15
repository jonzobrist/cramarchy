import QtQuick
import QtWebEngine

// The host owns regular tab views. Peek keeps ownership until promotion.
QtObject {
    required property var browser
    required property Component factory
    required property Item container
    readonly property var pages: ({})
    function owns(page) {
        return page && pages[page.tabId] === page
    }
    function attach(page, id) {
        page.parent = container
        page.tabId = id
        pages[id] = page
    }
    function activate(tab, account, point) {
        let page = pages[tab.id]
        if (page) {
            if (point) page.resumePoint = point
            page.view.lifecycleState = WebEngineView.LifecycleState.Active
            return page
        }
        page = factory.createObject(container, {tabId:tab.id, accountId:account})
        if (!page) return null
        pages[tab.id] = page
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
        if (page) page.askToClose()
    }
    function release(id) {
        const page = pages[id]
        if (!page) return
        delete pages[id]
        if (browser.cinema === page) browser.fullscreen(page, false)
        page.visible = false
        page.destroy()
    }
}

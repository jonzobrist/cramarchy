// Run only in an isolated Chromium test profile. Touch only the new tab.
(async () => {
    document.title = "Started"
    // Keep the load event pending until the extension has finished switching tabs.
    const img = document.createElement("img")
    img.src = "http://127.0.0.1:" + Number(location.hash.slice(1)) + "/wait"
    document.body.append(img)
    let id
    try {
        const self = await chrome.tabs.getCurrent()
        document.title = "Creating"
        const created = await chrome.tabs.create({active: false, url: "about:blank"})
        id = created.id
        document.title = "Selecting"
        const active = await chrome.tabs.update(id, {active: true})
        document.title = "Querying"
        const current = await chrome.tabs.query({active: true, windowId: self.windowId})
        if (!active.active || current.length !== 1 || current[0].id !== id) throw Error("selection")
        await chrome.tabs.update(self.id, {active: true})
        document.title = "Closing"
        await chrome.tabs.remove(id)
        const all = await chrome.tabs.query({windowId: self.windowId})
        if (all.some(t => t.id === id) || !all.some(t => t.id === self.id && t.active)) throw Error("close")
        document.title = "Lifecycle passed"
    } catch (error) {
        document.title = "Lifecycle failed " + error.message
    } finally {
        const done = new Image()
        done.src = img.src.replace("/wait", "/done")
        document.body.append(done)
    }
})()

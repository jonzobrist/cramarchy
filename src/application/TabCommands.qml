import QtQuick

// Local UI commands only. Web content and the external URL launcher have no
// dispatch endpoint. Look up the target again when a menu action is invoked.
QtObject {
    id: controller
    required property var browser
    readonly property var definitions: ({
        "tab.open":        ["browse", "close"],
        "tab.select":      ["browse", "none"],
        "tab.archive":     ["organize", "restore"],
        "tab.restore":     ["organize", "archive"],
        "tab.move":        ["organize", "move-back"],
        "tab.suspend":     ["suspend", "select"],
        "space.switch":    ["browse", "none"],
        "space.merge":     ["organize", "none"],
        "space.remove":    ["organize", "none"],
        "today.archive":   ["organize", "restore-individually"]
    })
    property var recent: new Map()
    function dispatch(name, args = {}, token = "") {
        if (!Object.prototype.hasOwnProperty.call(definitions, name))
            return {ok:false, error:"unknown_command"}
        const [capability, undo] = definitions[name]
        const result = {name, capability, undo, source:"ui", ok:false}
        if (!args || typeof args !== "object" || typeof token !== "string" || token.length > 128)
            return Object.assign(result, {error:"invalid_arguments"})
        const signature = token ? JSON.stringify([name, args]) : ""
        if (token && recent.has(token)) {
            const previous = recent.get(token)
            return previous.signature === signature ? Object.assign({}, previous.result) :
                    Object.assign(result, {error:"request_conflict"})
        }
        if (capability === "organize" && browser.damaged)
            return Object.assign(result, {error:"session_damaged"})
        const error = execute(name, args, result)
        if (error) return Object.assign(result, {error})
        result.ok = true
        if (token) {
            if (recent.size >= 128) recent.delete(recent.keys().next().value)
            recent.set(token, {signature, result:Object.assign({}, result)})
        }
        return result
    }
    function execute(name, args, result) {
        const w = browser
        const dest = w.spaceKeys.indexOf(args.spaceKey)
        const tab = w.tabById.get(args.id)
        switch (name) {
        case "tab.open":
            if (typeof args.url !== "string" || (args.url !== "about:blank" && !session.webOrigin(args.url)))
                return "invalid_url"
            if (w.nextId >= 2147483647) return "id_exhausted"
            result.id = w.nextId
            w.tabs = w.tabs.concat([blank(w.nextId++, w.space, args.url)])
            return w.activateTab(result.id) ? "" : "activation_failed"
        case "tab.select":
            if (!tab) return "missing_tab"
            return w.activateTab(tab.id) ? "" : "activation_failed"
        case "space.switch":
            if (dest < 0) return "missing_space"
            w.space = dest
            const last = newest(w.tabs, dest)
            return last ? execute("tab.select", {id:last.id}, result) :
                          execute("tab.open", {url:"about:blank"}, result)
        case "tab.suspend":
            if (privateMode || !w.tabSaver.enabled) return "disabled"
            if (w.tabSaver.outstanding) return "busy"
            if (args.id !== undefined && !tab) return "missing_tab"
            if (!w.tabSaver.sweep(true, Date.now(), session.availableMemoryMiB(), args.id))
                return "no_eligible_tabs"
            result.status = "checking"
            return ""
        case "tab.archive":
            if (!tab || tab.home) return "not_archivable"
            return archive([tab])
        case "today.archive":
            if (args.keepId !== -1 && !w.localTabs.some(t => t.id === args.keepId)) return "missing_tab"
            return archive(w.localTabs.filter(t => !t.home && t.id !== args.keepId))
        case "tab.restore":
            const item = w.archive.find(t => t.id === args.id)
            if (!item || tab) return "missing_archive"
            return commit({tabs:w.tabs.concat([item]), archive:w.archive.filter(t => t.id !== args.id),
                           selectedId:item.id, space:item.space}, [], {remove:[item.id], prepend:[]})
        case "tab.move":
            if (!tab) return "missing_tab"
            if (dest < 0) return "missing_space"
            if (tab.space === dest) return ""
            result.previousSpaceKey = w.spaceKeys[tab.space]
            const crossing = (w.profileIds[tab.space] || 0) !== (w.profileIds[dest] || 0)
            const moved = Object.assign({}, tab, {space:dest})
            if (crossing) delete moved.sleep
            return commit({tabs:w.tabs.map(t => t.id === tab.id ? moved : t)}, crossing ? [tab] : [],
                          null, {item:moved, from:result.previousSpaceKey})
        case "space.merge":
        case "space.remove":
            const source = w.spaceKeys.indexOf(args.sourceKey)
            if (source < 0 || dest < 0 || source === dest) return "invalid_spaces"
            return combine(source, dest, name === "space.remove")
        }
        return "unknown_command"
    }
    function blank(id, space, url) {
        return {id, space, url, title:"", home:"", folder:"", favorite:false, visited:Date.now()}
    }
    function newest(tabs, space) {
        return tabs.reduce((last,t) => t.space === space && (!last || t.visited > last.visited) ? t : last, null)
    }
    function archive(removed) {
        if (!removed.length) return ""
        const ids = new Set(removed.map(t => t.id))
        const ordered = removed.filter(t => t.url !== "about:blank").sort((a,b) => b.visited - a.visited)
        const prepend = ordered.slice(0, session.archiveLimit)
        const kept = session.archiveLimit - prepend.length
        const remove = browser.archive.slice(kept).map(t => t.id)
        const change = {tabs:browser.tabs.filter(t => !ids.has(t.id))}
        if (!prepend.length && !remove.length) return commit(change, removed)
        change.archive = prepend.concat(browser.archive.slice(0, kept))
        return commit(change, removed, {remove, prepend})
    }
    function combine(source, dest, remove) {
        const w = browser
        const remap = i => {
            const target = i === source ? dest : i
            return target > source ? target-1 : target
        }
        const crossing = (w.profileIds[source] || 0) !== (w.profileIds[dest] || 0)
        const relocate = t => {
            // Earlier spaces keep their position and account. Preserve their
            // objects so a merge does not invalidate unrelated row bindings.
            if (t.space < source) return t
            const item = Object.assign({}, t, {space:remap(t.space)})
            if (crossing && t.space === source) delete item.sleep
            return item
        }
        const affected = w.tabs.filter(t => t.space === source)
        const closing = remove ? affected.filter(t => t.url !== "about:blank") : []
        const archived = closing.length ? closing.concat(w.archive) : w.archive
        const omit = values => values.filter((_,i) => i !== source)
        const routes = w.spaces.map((_,i) => !remove && i === dest ?
            (w.routes[i] || []).concat(w.routes[source] || []) : w.routes[i] || [])
        const change = {
            tabs:w.tabs.filter(t => !remove || t.space !== source).map(relocate),
            routes:omit(routes), profileIds:omit(w.profileIds), engines:omit(w.engines),
            palettes:omit(w.palettes), space:remap(w.space), spaceKeys:omit(w.spaceKeys),
            spaceIcons:omit(w.spaces.map((_,i) => w.spaceIcon(i))), spaces:omit(w.spaces)
        }
        // Removing a trailing space with no archived items leaves all
        // archived positions unchanged. Do not copy or resend the list.
        if (archived !== w.archive || archived.length > session.archiveLimit ||
            archived.some(t => t.space >= source))
            change.archive = archived.slice(0,session.archiveLimit).map(relocate)
        return commit(change, remove || crossing ? affected : [])
    }
    // Derive the entire replacement selection before writing. A failed checkpoint
    // must leave even the active view, drafts and the old profile bindings intact.
    function commit(change, release, archiveEdit = null, move = null) {
        const w = browser
        const space = change.space ?? w.space
        let id = change.selectedId ?? w.selectedId
        if (!change.tabs.some(t => t.id === id && t.space === space)) {
            const next = newest(change.tabs, space)
            if (next) id = next.id
            else {
                if (w.nextId >= 2147483647) return "id_exhausted"
                id = w.nextId
                change.tabs.push(blank(id, space, "about:blank"))
                change.nextId = id + 1
                move = null // Adding a replacement tab changes membership.
            }
        }
        change.selectedId = id
        if (!w.checkpoint(change, false, archiveEdit, move)) return "save_failed"
        const activate = id !== w.selectedId || release.some(t => t.id === id)
        for (const t of release) w.releasePage(t)
        if (change.spaces) w.folded = ({})
        for (const key of Object.keys(change)) {
            if (key !== "selectedId") w[key] = change[key]
        }
        w.published(change)
        if (activate) w.activateTab(id)
        return ""
    }
}

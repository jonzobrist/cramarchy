import QtQuick

// Keep the list and its delegates alive for title, URL and mute changes.
// A structural change replaces only the differing contiguous span.
ListModel {
    id: model
    required property var browser
    property var positions: new Map()
    property var keys: []
    property int structuralChanges: 0
    property var listener: Connections {
        target: model.browser
        function onRowsChanged() { model.sync() }
    }
    Component.onCompleted: sync()
    function sync() {
        const rows = browser.rows
        if (!rows) return
        const index = new Map()
        const next = rows.map((r, i) => {
            if (r.tab) {
                index.set(r.tab.id, i)
                return "tab:" + r.tab.id
            }
            return r.divider ? "divider" : "folder:" + r.folder
        })
        let start = 0
        while (start < keys.length && keys[start] === next[start]) start++
        let end = keys.length, after = next.length
        while (end > start && after > start && keys[end-1] === next[after-1]) { end--; after-- }
        if (start !== end || start !== after) {
            if (end > start) remove(start, end - start)
            for (let i=start; i<after; ++i) insert(i, {rowRevision:0})
            structuralChanges++
        }
        positions = index
        keys = next
    }
    function touch(id) {
        const pos = positions.get(id)
        if (pos !== undefined) setProperty(pos, "rowRevision", get(pos).rowRevision + 1)
    }
}

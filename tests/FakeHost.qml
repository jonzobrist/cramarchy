import QtQuick
import QtWebEngine
import "../src/engine"
import "../src" as App

// Exercise the production host with a factory that never creates a renderer.
// The test controls callback order, including duplicates after destruction.
Window {
    id: fixture
    width: 420
    height: 300
    visible: true
    property var spaceKeys: ["home", "office"]
    property var profileIds: [0, 0]
    property var item: ({id:7, space:0, home:"", url:"about:blank"})
    readonly property var tabById: new Map([[7,item]])
    property var cinema: null
    property var events: []
    property var callbacks: []
    property int attempts: 0
    property bool failSave: false
    property int grants: 0
    property int denials: 0
    function safeUrl(url) { return url }
    function closeTab(tab) {
        ++attempts
        if (failSave) return {ok:false,error:"save_failed"}
        host.release(tab.id)
        return {ok:true}
    }
    function activate() { return host.activate(item,profileIds[item.space],null) }
    function request() { return host.requestClose(item.id) }
    function deliver(index, reason) { callbacks[index](reason) }
    function move(account) {
        item.space = 1
        profileIds = [0,account]
        host.reconcile()
    }
    function loseRenderer() { host.pages[7].cancelOperations("renderer_lost") }
    function release() { host.release(item.id) }
    function owns(page) { return host.owns(page) }
    function askPermission() {
        prompt.ask({isValid:true,origin:"http://127.0.0.1",
                    permissionType:WebEnginePermission.PermissionType.Geolocation,
                    grant:()=>++fixture.grants, deny:()=>++fixture.denials})
    }
    function cancelPermission() { prompt.cancel(); prompt.decide(true); prompt.decide(false) }
    App.SitePermission { id: prompt }
    TabHost {
        id: host
        browser: fixture
        container: fixture.contentItem
        onCloseFinished: (id,outcome) => fixture.events.push(id + ":" + outcome)
        factory: Component {
            Item {
                required property int tabId
                required property int accountId
                property string ownerSpaceKey
                property int generation: 0
                property var view: ({})
                property var pending: null
                function askToClose(done) {
                    pending = done
                    fixture.callbacks.push(done)
                }
                function cancelOperations(reason = "cancelled") {
                    ++generation
                    const done = pending
                    pending = null
                    if (done) done(reason)
                }
            }
        }
    }
}

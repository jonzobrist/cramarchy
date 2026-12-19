import QtQuick
import QtQuick.Controls

Popup {
    id: capture
    modal: true
    focus: true
    padding: 0
    dim: false
    background: Rectangle { color: "#22000000"; border.color: "white" }
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    property var source: null
    property int generation: 0
    property string address: ""
    property int requestId: 0
    function start(pane) {
        ++requestId
        const view = pane.view
        const corner = view.mapToItem(parent, 0, 0)
        source = pane
        generation = pane.generation
        address = view.url.toString()
        x = corner.x
        y = corner.y
        width = view.width
        height = view.height
        open()
    }
    signal completed(bool success)
    function copy(area) {
        const pane = source
        const token = generation
        const url = address
        const request = requestId
        const size = Qt.size(width, height)
        close()
        if (area.width < 2 || area.height < 2 || !pane || !pane.acceptsReply(token, url)) return
        if (!pane.view.grabToImage(result => {
            if (request !== requestId || !pane || !pane.acceptsReply(token, url)) return
            completed(session.copyRegion(result.image, area, size))
        })) completed(false)
    }
    contentItem: MouseArea {
        id: selection
        cursorShape: Qt.CrossCursor
        property point start
        onPressed: event => start = Qt.point(event.x, event.y)
        onReleased: capture.copy(Qt.rect(region.x, region.y, region.width, region.height))
        Rectangle {
            id: region
            visible: selection.pressed
            x: Math.min(selection.mouseX, selection.start.x)
            y: Math.min(selection.mouseY, selection.start.y)
            width: Math.abs(selection.mouseX - selection.start.x)
            height: Math.abs(selection.mouseY - selection.start.y)
            color: "#3355aaff"
            border.color: "white"
            border.width: 2
        }
        Label {
            anchors.centerIn: parent
            visible: !selection.pressed
            text: qsTr("Drag to copy a region · Esc to cancel")
            padding: 12
            color: "white"
            background: Rectangle { radius: 10; color: "#272734" }
        }
    }
    onClosed: source = null
}

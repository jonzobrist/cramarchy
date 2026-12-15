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
    property var page
    function start(view) {
        const corner = view.mapToItem(parent, 0, 0)
        page = view
        x = corner.x
        y = corner.y
        width = view.width
        height = view.height
        open()
    }
    signal completed(bool success)
    function copy(area) {
        const view = page
        const address = view.url.toString()
        const size = Qt.size(width, height)
        close()
        if (area.width < 2 || area.height < 2) return
        if (!view.grabToImage(result => {
            completed(!!view && view.url.toString() === address && session.copyRegion(result.image, area, size))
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
    onClosed: page = null
}

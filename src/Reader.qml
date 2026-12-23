import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SurfaceDialog {
    id: reader
    anchors.centerIn: parent
    width: Math.min(810, parent.width - 30)
    height: parent.height - 40
    modal: true
    focus: true
    property string article: ""
    property int size: 19
    property bool dark: false
    property int requestId: 0
    function read(pane) {
        const request = ++requestId
        const token = pane.generation
        const view = pane.view
        const address = view.url.toString()
        view.runJavaScript(`(() => {
            const scope = document.querySelector("article") || document.querySelector("main,[role=main]") || document.body;
            if (!scope) return "";
            const text = Array.from(scope.querySelectorAll("h1,h2,h3,h4,p,pre,li,blockquote"))
                .filter(e => !e.closest("nav,aside,footer,form,[hidden],[aria-hidden=true]") &&
                    !e.parentElement?.closest("li,blockquote,pre") && e.getClientRects().length)
                .map(e => e.innerText.trim()).filter(Boolean).join("\\n\\n");
            return (text || scope.innerText).slice(0, 1000000);
        })()`, 1, text => {
            if (request !== requestId || !pane || !pane.acceptsReply(token, address)) return
            article = text || qsTr("No readable text found on this page.")
            open()
            scroll.contentItem.contentY = 0
        })
    }
    background: Rectangle { radius: 14; color: reader.dark ? "#202126" : "#fbf8f0" }
    contentItem: ColumnLayout {
        RowLayout {
            Label { text: qsTr("Reader"); color: reader.dark ? "#f9f8fa" : "#272630"; Layout.fillWidth: true }
            ToolButton { text: "A−"; enabled: reader.size > 13; onClicked: reader.size -= 2 }
            ToolButton { text: "A+"; enabled: reader.size < 33; onClicked: reader.size += 2 }
            Button { text: reader.dark ? qsTr("Light") : qsTr("Dark"); onClicked: reader.dark = !reader.dark }
            Button { text: qsTr("Done"); onClicked: reader.close() }
        }
        ScrollView {
            id: scroll
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            contentWidth: availableWidth
            TextArea {
                readOnly: true
                selectByMouse: true
                padding: 24
                textFormat: TextEdit.PlainText
                font.family: "serif"
                font.pixelSize: reader.size
                text: reader.article
                color: reader.dark ? "#f9f8fa" : "#272630"
                wrapMode: TextEdit.Wrap
                background: Item {}
            }
        }
    }
    onClosed: article = ""
}

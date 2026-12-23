import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine

SurfaceDialog {
    id: panel
    required property var browser
    anchors.centerIn: parent
    width: Math.min(650, parent.width - 28)
    height: Math.min(570, parent.height - 28)
    title: qsTr("Task manager · sidebar tabs")
    modal: true
    standardButtons: Dialog.Close
    property var loaded: []
    function refresh() {
        loaded = browser.tabs.filter(t => browser.pages[t.id])
    }
    onOpened: {
        mode.currentIndex = browser.saverMode
        exceptions.text = browser.keepHosts.join(", ")
        refresh()
    }
    Timer { interval: 2000; repeat: true; running: panel.visible; onTriggered: panel.refresh() }
    contentItem: ColumnLayout {
        spacing: 10
        RowLayout {
            Label { text: qsTr("Background tabs") }
            ComboBox {
                id: mode
                Layout.fillWidth: true
                model: {
                    const options = [qsTr("Keep loaded"), qsTr("Freeze after 5 minutes"), qsTr("Freeze after 5 minutes and unload after 30")]
                    if (!privateMode) options.push(qsTr("Adaptive · save to disk and suspend"))
                    return options
                }
                onActivated: { panel.browser.saverMode = currentIndex; panel.browser.manageBackground(); panel.browser.save() }
            }
        }
        Label {
            Layout.fillWidth: true
            text: panel.browser.saverMode === 3 ?
                qsTr("Keeps three recent background tabs warm. Suspends others after 2 minutes, sooner when RAM is low. Pages reload on return. Unsaved app state may be lost.") :
                qsTr("Only idle pages recommended by Chromium are eligible. Unloaded pages reload when selected and can lose unsaved work. Pins and audible tabs stay active.")
            wrapMode: Text.Wrap
        }
        RowLayout {
            Label { text: qsTr("Keep active") }
            TextField {
                id: exceptions
                Layout.fillWidth: true
                placeholderText: "example.org, mail.example.org"
                readonly property var hosts: text.split(/[,\s]+/).filter(Boolean).map(h => session.routeHost(h))
                readonly property bool valid: hosts.every(h => !!h)
                color: valid ? panel.palette.text : "tomato"
            }
            Button {
                text: qsTr("Apply")
                enabled: exceptions.valid
                onClicked: {
                    panel.browser.keepHosts = exceptions.hosts
                    panel.browser.manageBackground()
                    panel.browser.save()
                }
            }
        }
        RowLayout {
            visible: panel.browser.saverMode === 3
            Button { text: qsTr("Suspend idle tabs now"); enabled: !panel.browser.tabSaver.outstanding; onClicked: panel.browser.suspendIdle() }
            Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: panel.browser.tabSaver.status }
        }
        Label {
            text: qsTr("%1 views · %2 tabs").arg(panel.loaded.length).arg(panel.browser.tabs.length) +
                (panel.browser.saverMode === 3 && panel.browser.tabSaver.availableMiB >= 0 ?
                 qsTr(" · %1 MiB available").arg(panel.browser.tabSaver.availableMiB) : "")
        }
        ListView {
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            model: panel.loaded
            delegate: ItemDelegate {
                id: taskRow
                required property var modelData
                readonly property var page: panel.browser.pages[modelData.id]?.view
                width: ListView.view.width
                onClicked: { panel.close(); panel.browser.selectTab(modelData.id) }
                contentItem: RowLayout {
                    Label { Layout.fillWidth: true; textFormat: Text.PlainText; text: panel.browser.caption(modelData); elide: Text.ElideRight }
                    Label { text: taskRow.page?.recentlyAudible ? qsTr("Playing") :
                        taskRow.page?.lifecycleState === WebEngineView.LifecycleState.Frozen ? qsTr("Frozen") :
                        taskRow.page?.lifecycleState === WebEngineView.LifecycleState.Discarded ? qsTr("Unloaded") : qsTr("Active") }
                    Label { text: "PID " + (taskRow.page?.renderProcessPid || "—") }
                    Button {
                        objectName: "suspendTab-" + taskRow.modelData.id
                        visible: panel.browser.tabSaver.enabled && taskRow.modelData.id !== panel.browser.selectedId
                        text: qsTr("Suspend")
                        enabled: !panel.browser.tabSaver.outstanding && !!taskRow.page &&
                                 panel.browser.tabSaver.eligible(taskRow.modelData, panel.browser.pages[taskRow.modelData.id])
                        onClicked: panel.browser.suspendIdle(taskRow.modelData.id)
                    }
                }
            }
        }
    }
}

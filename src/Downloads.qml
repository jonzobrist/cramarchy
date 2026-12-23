import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine

SurfaceDialog {
    id: panel
    objectName: "downloads"
    title: qsTr("Downloads")
    anchors.centerIn: parent
    width: Math.min(520, parent.width - 40)
    modal: true
    focus: true
    standardButtons: Dialog.Close
    property var transfers: []
    readonly property bool busy: transfers.some(d => d && !d.isFinished)

    function receive(download) {
        transfers = [download].concat(transfers)
        open()
    }
    Connections {
        target: leftProfile
        function onDownloadRequested(download) { panel.receive(download) }
    }
    Connections {
        target: rightProfile
        function onDownloadRequested(download) { panel.receive(download) }
    }
    contentItem: ColumnLayout {
        Label {
            visible: panel.transfers.length === 0
            text: qsTr("No downloads this session")
        }
        ListView {
            id: list
            Layout.fillWidth: true
            implicitHeight: Math.min(panel.parent.height * 0.5, contentHeight)
            clip: true
            spacing: 12
            model: panel.transfers
            delegate: ColumnLayout {
                id: row
                required property var modelData
                width: list.width
                readonly property bool pending: modelData.state === WebEngineDownloadRequest.DownloadRequested
                Label {
                    Layout.fillWidth: true
                    text: row.modelData.downloadFileName
                    textFormat: Text.PlainText
                    font.bold: true
                    elide: Text.ElideMiddle
                }
                Label {
                    Layout.fillWidth: true
                    text: row.modelData.downloadDirectory
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                }
                ProgressBar {
                    Layout.fillWidth: true
                    visible: !row.pending && !row.modelData.isFinished
                    indeterminate: row.modelData.totalBytes <= 0
                    value: row.modelData.receivedBytes / Math.max(1, row.modelData.totalBytes)
                }
                RowLayout {
                    Label {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        text: {
                            switch (row.modelData.state) {
                            case WebEngineDownloadRequest.DownloadCompleted: return qsTr("Saved")
                            case WebEngineDownloadRequest.DownloadCancelled: return qsTr("Canceled")
                            case WebEngineDownloadRequest.DownloadInterrupted: return row.modelData.interruptReasonString
                            case WebEngineDownloadRequest.DownloadRequested: return qsTr("Save this file?")
                            default: return Qt.locale().formattedDataSize(row.modelData.receivedBytes)
                            }
                        }
                    }
                    Button {
                        visible: row.pending
                        text: qsTr("Save")
                        objectName: "saveDownload"
                        onClicked: row.modelData.accept()
                    }
                    Button {
                        visible: !row.modelData.isFinished
                        text: qsTr("Cancel")
                        onClicked: row.modelData.cancel()
                    }
                }
            }
        }
    }
}

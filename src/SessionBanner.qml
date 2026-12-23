import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: banner
    required property var browser
    readonly property bool error: browser.damaged || browser.saveFailed
    readonly property color tone: error ? (theme.light ? "#a31a39" : "#ff8398")
        : browser.cleanupPending ? (theme.light ? "#885000" : "#ffce72") : theme.accent
    visible: error || browser.cleanupPending || browser.recovered
    implicitHeight: column.implicitHeight + 20
    radius: 10
    color: Qt.tint(theme.background, Qt.alpha(tone, 0.10))
    border.color: Qt.alpha(tone, 0.6)
    ColumnLayout {
        id: column
        x: 10; y: 10
        width: parent.width - 20
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.weight: Font.DemiBold
            color: banner.tone
            text: browser.damaged ? qsTr("Saving disabled") : browser.saveFailed ? qsTr("Save failed")
                : browser.cleanupPending ? qsTr("Cleaning up") : qsTr("Session restored")
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.foreground
            text: browser.damaged ? qsTr("Session unreadable. Close Cramarchy and run cramarchy doctor.")
                : browser.saveFailed ? qsTr("Current changes may be lost on exit.")
                : browser.cleanupPending ? qsTr("Data cleared. Retrying disk cleanup…")
                : qsTr("Opened the previous session.")
        }
        SurfaceButton {
            visible: !browser.damaged && (browser.saveFailed || !browser.cleanupPending)
            text: browser.saveFailed ? qsTr("Retry save") : qsTr("Dismiss")
            onClicked: {
                if (browser.saveFailed) browser.save()
                else browser.recovered = false
            }
        }
    }
}

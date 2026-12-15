import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: start
    required property int searchEngine
    required property bool desktopColors
    signal navigate(string target)
    readonly property color ink: desktopColors ? theme.foreground : "#303350"
    gradient: Gradient {
        GradientStop { position: 0; color: start.desktopColors ? theme.background : "#e8ebff" }
        GradientStop { position: 1; color: start.desktopColors ? Qt.tint(theme.background, Qt.alpha(theme.accent, 0.07)) : "#faf3f4" }
    }
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(500, start.width - 44)
        spacing: 17
        Image {
            Layout.alignment: Qt.AlignHCenter
            source: "qrc:/cramarchy.svg"
            sourceSize: Qt.size(60,60)
        }
        TextField {
            id: input
            objectName: "startSearch"
            Layout.fillWidth: true
            implicitHeight: 52
            leftPadding: 44
            font.pixelSize: 16
            color: start.ink
            placeholderTextColor: Qt.alpha(start.ink, 0.58)
            placeholderText: qsTr("Search or enter address")
            background: Rectangle {
                color: start.desktopColors ? Qt.alpha(start.ink, 0.07) : "#dfffffff"
                border.color: input.activeFocus ? theme.accent : Qt.alpha(start.ink, 0.09)
                radius: 16
                IconButton {
                    x: 8; anchors.verticalCenter: parent.verticalCenter
                    glyph: "search"; hint: ""; ink: start.ink; enabled: false; opacity: 0.55
                }
            }
            onAccepted: {
                const target = session.destination(text, start.searchEngine)
                if (target) {
                    clear()
                    start.navigate(target)
                }
            }
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            text: privateMode ? qsTr("Private window") : ["DuckDuckGo", "Google", "Brave"][start.searchEngine]
            color: start.ink
            font.pixelSize: 13
            opacity: 0.65
        }
    }
}

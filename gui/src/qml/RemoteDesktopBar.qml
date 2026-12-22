import QtQuick
import QtQuick.Layouts
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C

// Remote desktop (docs/remote-desktop.md): while the host lets somebody control this computer (or
// the game computer), a red bar says so at the top of the screen, above every window, with Stop.
// It is a window of its own because the host mostly looks at the shared desktop, not at this app.
Window {
    id: bar

    readonly property var session: Chiaki.session
    readonly property var names: !!session && session.coplayHosting ? session.coplayDesktopGuests : []
    readonly property bool gameComputer: !!session && session.gameComputer
    readonly property string who: names.length === 0 ? ""
                                : names.length === 1 ? names[0]
                                : names.length === 2 ? qsTr("%1 and %2").arg(names[0]).arg(names[1])
                                : qsTr("%1 and %2 others").arg(names[0]).arg(names.length - 1)

    // Above everything, never taking the keys; on a Mac a tool window would hide whenever another app is in front
    flags: (Qt.platform.os === "osx" ? Qt.Window : Qt.Tool) | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
           | Qt.WindowDoesNotAcceptFocus | Qt.NoDropShadowWindowHint
    color: "transparent"
    visible: names.length > 0
    width: content.implicitWidth + 16
    height: content.implicitHeight + 16
    x: Screen.virtualX + Math.round((Screen.width - width) / 2)
    y: Screen.virtualY + 10
    title: qsTr("Remote desktop")

    Rectangle {
        id: content
        anchors.centerIn: parent
        implicitWidth: row.implicitWidth + 20
        implicitHeight: 44
        radius: height / 2
        color: C.Theme.bad
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.25)

        RowLayout {
            id: row
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 14
            spacing: 10

            // A light that breathes: somebody may be at the pointer any moment
            Rectangle {
                Layout.preferredWidth: 10
                Layout.preferredHeight: 10
                radius: 5
                color: "white"
                SequentialAnimation on opacity {
                    running: bar.visible
                    loops: Animation.Infinite
                    NumberAnimation { from: 1; to: 0.35; duration: 900; easing.type: Easing.InOutSine }
                    NumberAnimation { from: 0.35; to: 1; duration: 900; easing.type: Easing.InOutSine }
                }
            }

            C.Icon {
                iconName: "remote-desktop"
                size: 18
                color: "white"
            }

            Text {
                textFormat: Text.PlainText
                text: bar.gameComputer ? qsTr("%1 can control the game computer").arg(bar.who)
                                       : qsTr("%1 can control this computer").arg(bar.who)
                color: "white"
                font.pixelSize: 14
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.maximumWidth: 420
            }

            Rectangle {
                Layout.preferredWidth: stopLabel.implicitWidth + 28
                Layout.preferredHeight: 30
                radius: 15
                color: stopArea.pressed ? Qt.rgba(1, 1, 1, 0.82) : stopArea.containsMouse ? Qt.rgba(1, 1, 1, 0.94) : "white"

                Text {
                    id: stopLabel
                    anchors.centerIn: parent
                    text: qsTr("Stop")
                    color: C.Theme.bad
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                }

                MouseArea {
                    id: stopArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: bar.session.coplayStopDesktop()
                }
            }
        }
    }
}

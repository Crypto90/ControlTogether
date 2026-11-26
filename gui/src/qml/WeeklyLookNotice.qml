import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "controls" as C

// This week's look, once per look (Chiaki.scenes.weeklyNotice, docs/stream-scenes.md): its
// picture, its name and a line, in the main window and never during a session (Main.qml says
// when). See it opens Settings › Stream scenes at the looks; a supporter installs it from here,
// or it is ready to use when it came by itself. Return answers, Escape is Not now.
QQC.Popup {
    id: notice
    /** As LiveScenes gives it: id, name, previewUrl, accent, and the next look's hint and weekday. */
    property var look: ({})
    /** The look as the project's list has it now (installed, busy): Install becomes Ready to use. */
    readonly property var store: (Chiaki.scenes ? Chiaki.scenes.storeLooks : []).find(l => l.id === notice.look.id) || ({})
    readonly property bool supporter: !!(Chiaki.settings.supporterStatus || {}).valid
    readonly property color accent: notice.look.accent || notice.store.accent || C.Theme.focus
    /** Opens the looks: Main.qml does it. */
    signal seeIt()

    parent: QQC.Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: parent ? Math.min(480, parent.width - 32) : 480
    modal: true
    focus: true
    padding: 14
    closePolicy: QQC.Popup.CloseOnEscape

    onOpened: primary.forceActiveFocus(Qt.TabFocusReason)

    background: Rectangle {
        radius: 16
        color: C.Theme.popup
        border.width: 1
        border.color: C.Theme.lineStrong
    }

    QQC.Overlay.modal: Rectangle {
        color: Qt.rgba(5 / 255, 5 / 255, 20 / 255, 0.62)
    }

    contentItem: RowLayout {
        spacing: 14

        // Its picture, as the list shows it, with round corners
        Rectangle {
            Layout.preferredWidth: 132
            Layout.preferredHeight: 99
            Layout.alignment: Qt.AlignTop
            color: notice.accent
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: thumbMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }

            Image {
                anchors.fill: parent
                visible: status === Image.Ready
                source: notice.look.previewUrl || ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }

            Rectangle {
                id: thumbMask
                anchors.fill: parent
                radius: 11
                visible: false
                layer.enabled: true
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            RowLayout {
                spacing: 6

                // The app's own icon
                Image {
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                    sourceSize: Qt.size(32, 32)
                    source: C.Theme.iconBase + "app-icon.svg"
                }

                Text {
                    textFormat: Text.PlainText
                    font.pixelSize: 11
                    font.weight: Font.ExtraBold
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.9
                    color: Qt.tint(notice.accent, Qt.rgba(1, 1, 1, 0.25))
                    text: qsTr("New look this week")
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 5
                elide: Text.ElideRight
                textFormat: Text.PlainText
                font.pixelSize: 17
                font.weight: Font.ExtraBold
                color: C.Theme.text
                text: notice.look.name || ""
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 3
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                font.pixelSize: 13
                lineHeight: 1.1
                color: C.Theme.textSoft
                text: (notice.supporter ? qsTr("Included for you as a supporter.") : qsTr("Scenes, alerts and music of its own for your stream."))
                      + ((notice.look.hint || "").length > 0 ? " " + qsTr("Next %1: “%2”").arg(notice.look.weekday || "").arg(notice.look.hint) : "")
            }

            RowLayout {
                Layout.topMargin: 10
                spacing: 8

                // See it; for a supporter Install, or Ready to use once it is here
                C.PillButton {
                    id: primary
                    readonly property bool here: !!notice.store.installed
                    readonly property bool install: notice.supporter && !here
                    small: true
                    kind: "brand"
                    iconName: notice.store.busy ? "" : install ? "download" : notice.supporter ? "check" : ""
                    text: notice.store.busy ? qsTr("Installing…") : install ? qsTr("Install") : notice.supporter ? qsTr("Ready to use") : qsTr("See it")
                    enabled: !notice.store.busy
                    onClicked: {
                        if (install)
                            Chiaki.scenes.addStoreLook(notice.look.id);
                        else
                            notice.seeIt();
                    }
                }

                C.PillButton {
                    small: true
                    text: qsTr("Not now")
                    onClicked: notice.close()
                }
            }
        }
    }
}

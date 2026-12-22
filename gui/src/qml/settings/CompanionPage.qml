import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import ".." as App
import "../controls" as C
import "../scenes" as Scenes

// The companion (Chiaki.companion, docs/companion.md): a phone, a tablet or a second window that shows the app and works
// it. The code to scan lives only while this page is on the screen; who opens it is asked about here.
C.SettingsPage {
    id: page
    title: qsTr("Companion")
    description: qsTr("Your phone or tablet beside the game as a second screen: scenes, chat, players and more, without the stream menu.")

    readonly property var companion: Chiaki.companion
    readonly property var devices: companion ? companion.devices : []
    readonly property var rightsWords: [qsTr("Only look"), qsTr("Stream and chat"), qsTr("Everything")]

    /** The code is on the screen: in Streamer mode only after a click, as it shows to whoever films the screen. */
    property bool shownAnyway: false
    readonly property bool hiddenForStream: Chiaki.settings.streamerMode && !shownAnyway
    readonly property bool codeWanted: page.visible && !!companion && companion.supported && companion.on && !hiddenForStream
    property bool pairs: false
    function followCode() {
        if (pairs === codeWanted || !companion)
            return;
        pairs = codeWanted;
        companion.pairing(pairs);
    }
    onCodeWantedChanged: followCode()
    onVisibleChanged: if (!visible) shownAnyway = false
    Component.onCompleted: followCode()
    Component.onDestruction: if (pairs) companion.pairing(false)

    TextEdit {
        id: clipboard
        visible: false
    }

    function copyLink() {
        clipboard.text = page.companion.link;
        clipboard.selectAll();
        clipboard.copy();
        clipboard.text = "";
        copied.restart();
    }

    Timer {
        id: copied
        interval: 1500
    }

    C.SettingsGroup {
        C.SettingsRow {
            title: qsTr("Companion")
            subtitle: page.companion && page.companion.problem ? page.companion.problem
                    : page.companion.here === 1 ? qsTr("One device is connected now.")
                    : page.companion.here > 1 ? qsTr("%1 devices are connected now.").arg(page.companion.here)
                    : qsTr("Devices you let in once connect by themselves while the app is open.")
            keywords: qsTr("companion phone tablet second screen remote control panel deck qr code")
            enabled: page.companion.supported
            switchItem: companionOn
            C.Toggle {
                id: companionOn
                Accessible.name: qsTr("Companion")
                checked: page.companion.on
                onToggled: page.companion.on = checked
            }
        }
    }

    App.CompanionAsk {
        Layout.fillWidth: true
        visible: wanted
        keys: true
    }

    C.SettingsGroup {
        id: connect
        visible: page.companion.on && !page.companion.problem
        title: qsTr("Connect a device")

        Item {
            readonly property bool isSettingRow: true
            readonly property string title: qsTr("Connect a device")
            readonly property string keywords: qsTr("scan qr code camera pair link browser window")
            Layout.fillWidth: true
            implicitHeight: how.implicitHeight + 44

            GridLayout {
                id: how
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: 22; rightMargin: 22 }
                columns: width < 520 ? 1 : 2
                columnSpacing: 26
                rowSpacing: 18

                Item {
                    Layout.preferredWidth: 204
                    Layout.preferredHeight: 204
                    Layout.alignment: Qt.AlignHCenter

                    Scenes.QrCode {
                        anchors.fill: parent
                        visible: rows.length > 0
                        radius: 16
                        rows: page.companion.link ? Chiaki.qrRows(page.companion.link) || [] : []
                        Accessible.role: Accessible.Graphic
                        Accessible.name: qsTr("QR code of the companion")
                    }

                    Rectangle {
                        anchors.fill: parent
                        visible: !page.companion.link
                        radius: 16
                        color: C.Theme.field
                        border.width: 1
                        border.color: C.Theme.line

                        ColumnLayout {
                            anchors.centerIn: parent
                            width: parent.width - 32
                            spacing: 12
                            visible: page.hiddenForStream

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                text: qsTr("Hidden, as Streamer mode is on")
                                color: C.Theme.textSoft
                                font.pixelSize: 13
                            }

                            C.PillButton {
                                Layout.alignment: Qt.AlignHCenter
                                small: true
                                iconName: "eye"
                                text: qsTr("Show the code")
                                onClicked: page.shownAnyway = true
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 14

                    Repeater {
                        model: [
                            { head: qsTr("Scan the code"), line: qsTr("With the camera of the phone or tablet. No app is needed, it opens in the browser.") },
                            { head: qsTr("Say what it may do"), line: qsTr("This app asks you, once for each device. You can change it below at any time.") },
                            { head: qsTr("Put it on the home screen"), line: qsTr("Then it opens like an app, and connects by itself.") }
                        ]

                        RowLayout {
                            required property var modelData
                            required property int index
                            Layout.fillWidth: true
                            spacing: 12

                            Rectangle {
                                Layout.alignment: Qt.AlignTop
                                implicitWidth: 26
                                implicitHeight: 26
                                radius: 13
                                color: Qt.rgba(140 / 255, 82 / 255, 1, 0.24)
                                Text {
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: parent.parent.index + 1
                                    color: "#ddd0ff"
                                    font.pixelSize: 13
                                    font.weight: Font.ExtraBold
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Text {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: parent.parent.modelData.head
                                    wrapMode: Text.WordWrap
                                    color: C.Theme.text
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: parent.parent.modelData.line
                                    wrapMode: Text.WordWrap
                                    color: C.Theme.textSoft
                                    font.pixelSize: 13
                                }
                            }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8

                        C.PillButton {
                            small: true
                            enabled: !!page.companion.link
                            iconName: copied.running ? "check" : "copy"
                            text: copied.running ? qsTr("Copied") : qsTr("Copy the link")
                            onClicked: page.copyLink()
                        }

                        // For a second monitor
                        C.PillButton {
                            small: true
                            enabled: !!page.companion.link
                            iconName: "external"
                            text: qsTr("Open on this computer")
                            onClicked: Qt.openUrlExternally(page.companion.link)
                        }
                    }
                }
            }
        }
    }

    C.SettingsGroup {
        visible: page.devices.length > 0
        title: qsTr("Your devices")

        Repeater {
            model: page.devices

            C.SettingsRow {
                id: row
                required property var modelData
                property bool renaming: false
                title: modelData.name
                subtitle: modelData.here ? qsTr("Connected now") : qsTr("Connects by itself when it opens the companion")
                keywords: qsTr("companion device forget remove rights")
                textMinimum: 180

                C.Icon {
                    visible: !row.renaming
                    iconName: row.modelData.kind === "phone" ? "phone" : row.modelData.kind === "tablet" ? "tablet" : "monitor"
                    size: 20
                    color: row.modelData.here ? C.Theme.good : C.Theme.textDim
                }

                C.Field {
                    id: newName
                    visible: row.renaming
                    implicitWidth: 220
                    Accessible.name: qsTr("The device's name")
                    maximumLength: 40
                    onAccepted: row.rename()
                    Keys.onEscapePressed: row.renaming = false
                }

                C.IconButton {
                    small: true
                    iconName: row.renaming ? "check" : "pencil"
                    tip: row.renaming ? qsTr("Keep this name") : qsTr("Give it another name")
                    onClicked: {
                        if (row.renaming) {
                            row.rename();
                            return;
                        }
                        newName.text = row.modelData.name;
                        row.renaming = true;
                        newName.forceActiveFocus(Qt.TabFocusReason);
                        newName.selectAll();
                    }
                }

                C.Dropdown {
                    visible: !row.renaming
                    Accessible.name: qsTr("What %1 may do").arg(row.modelData.name)
                    model: page.rightsWords
                    currentIndex: row.modelData.rights - 1
                    onActivated: (index) => page.companion.setRights(row.modelData.id, index + 1)
                }

                C.IconButton {
                    visible: !row.renaming
                    small: true
                    iconName: "trash"
                    tip: qsTr("Forget this device")
                    onClicked: page.companion.forget(row.modelData.id)
                }

                function rename() {
                    row.renaming = false;
                    page.companion.rename(row.modelData.id, newName.text);
                }
            }
        }
    }

    Text {
        Layout.fillWidth: true
        text: qsTr("Only devices you let in here get in, each with a key of its own. The connection is encrypted and goes straight from device to device. Stream keys and sign-ins never leave this computer.")
        wrapMode: Text.WordWrap
        lineHeight: 1.15
        color: C.Theme.textDim
        font.pixelSize: 13
    }
}

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "controls" as C

// Adds the app to Steam as a non-Steam game; what happens shows in a note over the page.
DialogView {
    id: dialog
    property bool opening: false
    property bool succeeded: false
    property bool fromReminder
    /** Where Steam is, when chosen; empty: found by itself. */
    property var steamBasePath: ""
    title: qsTr("Steam shortcut")
    buttonText: qsTr("Create")
    buttonEnabled: name.text.trim() && !opening
    function close() {
        root.closeDialog();
        if(dialog.fromReminder && Chiaki.settings.remotePlayAsk)
        {
            if(!Chiaki.settings.psnRefreshToken || !Chiaki.settings.psnAuthToken || !Chiaki.settings.psnAuthTokenExpiry || !Chiaki.settings.psnAccountId)
                root.showPsnReminder();
            else
                Chiaki.settings.remotePlayAsk = false;
        }
    }
    onAccepted: {
        opening = true;
        logDialog.begin();
        logDialog.open();
        Chiaki.createSteamShortcut(name.text.trim(), options.text.trim(), function(msg, ok, done) {
            if(ok)
            {
                succeeded = true;
                Chiaki.settings.addSteamShortcutAsk = false;
            }
            logDialog.add(msg, ok, done);
            if (done)
                opening = false;
        }, dialog.steamBasePath);
    }

    Item {
        id: page

        C.FormCard {
            title: qsTr("Start from Steam")
            text: qsTr("Adds PSRemotePlayTogether to Steam as a non-Steam game, with artwork and a controller layout. Steam has to be restarted afterwards.")

            ColumnLayout {
                width: Math.min(512, page.width - 80)
                spacing: 6

                Text {
                    text: qsTr("Name in Steam")
                    color: C.Theme.textSoft
                    font.pixelSize: 13
                    font.weight: Font.Bold
                }

                C.Field {
                    id: name
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Name in Steam")
                    text: Chiaki.settings.currentProfile ? qsTr("PSRemotePlayTogether ") + Chiaki.settings.currentProfile: qsTr("PSRemotePlayTogether")
                    firstInFocusChain: true
                }

                Text {
                    Layout.topMargin: 10
                    text: qsTr("Launch options (optional)")
                    color: C.Theme.textSoft
                    font.pixelSize: 13
                    font.weight: Font.Bold
                }

                C.Field {
                    id: options
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Launch options")
                    hint: qsTr("None")
                    text: Chiaki.settings.currentProfile ? qsTr("--profile=") + Chiaki.settings.currentProfile : ""
                }

                Text {
                    Layout.topMargin: 10
                    text: qsTr("Steam folder")
                    color: C.Theme.textSoft
                    font.pixelSize: 13
                    font.weight: Font.Bold
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    // Where Steam is: shown, not typed
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 40
                        radius: C.Theme.radiusField
                        color: Qt.rgba(1, 1, 1, 0.03)
                        border.width: 1
                        border.color: C.Theme.line

                        C.Icon {
                            id: folderIcon
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            iconName: "folder"
                            size: 16
                            color: C.Theme.textSoft
                        }

                        Text {
                            anchors {
                                left: folderIcon.right
                                right: parent.right
                                verticalCenter: parent.verticalCenter
                                leftMargin: 8
                                rightMargin: 12
                            }
                            elide: Text.ElideMiddle
                            text: dialog.steamBasePath ? dialog.steamBasePath : qsTr("Found by itself")
                            color: dialog.steamBasePath ? C.Theme.text : C.Theme.textSoft
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                    }

                    C.PillButton {
                        id: choosePathButton
                        small: true
                        text: qsTr("Choose another…")
                        Accessible.name: qsTr("Choose another Steam folder")
                        lastInFocusChain: true
                        onClicked: {
                            dialog.steamBasePath = Chiaki.settings.chooseSteamBasePath();
                        }
                    }
                }
            }
        }

        // While the game is added, then how it went: Steam shows it after a restart
        C.ProgressDialog {
            id: logDialog
            kicker: qsTr("Steam")
            workingIcon: "gamepad"
            workingTitle: qsTr("Adding to Steam")
            doneTitle: qsTr("Added to Steam")
            failedTitle: qsTr("Not added to Steam")
            status: qsTr("Writing the shortcut and its pictures…")
            doneText: qsTr("%1 shows up in Steam once Steam has been restarted.").arg(name.text.trim())
            failedText: qsTr("The shortcut couldn't be written. The reason is below.")
            onClosed: if (dialog.succeeded) dialog.close();
        }
    }
}

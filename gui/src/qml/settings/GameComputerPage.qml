import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "../controls" as C

// This computer as a game computer (docs/game-computer.md): controltogether-host, which comes with the app,
// lets the other computers play on this one like on a console. Switched on and off here, with what
// it can do on this computer, the paired apps and its updates (GameComputerSetup, Chiaki.thisComputer).
C.SettingsPage {
    id: page
    title: qsTr("Game computer")
    description: qsTr("Let your other computers play on this one, like on a console: its screen and sound, and controllers for up to four players, also with friends.")

    readonly property QtObject thisPc: Chiaki.thisComputer
    readonly property var status: thisPc ? thisPc.status : ({})
    readonly property bool known: thisPc ? thisPc.known : false
    readonly property bool on: thisPc ? thisPc.enabled : false
    readonly property bool runs: !!status.runs
    readonly property var apps: status.apps || []

    Component.onCompleted: if (page.thisPc) page.thisPc.refresh()

    // Set up controllers (Chiaki.pcSetUpControllers): while the system asks, and what came of it
    property bool settingUp: false
    property string setUpNote: ""
    /** Its one click did not work, so the command is shown after all (Linux). */
    property bool setUpFailed: false
    readonly property bool padsMissing: !page.status.controllersOnMac && (page.status.controllers || "").length > 0
    readonly property bool showCommand: page.padsMissing && (page.status.controllersFix || "").length > 0
        && (!page.status.controllersSetUp || page.setUpFailed)

    Connections {
        target: Chiaki
        function onPcControllersSetUp(result, why) {
            if (!page.settingUp)
                return;
            page.settingUp = false;
            // 0 done, 1 restart first, 2 cancelled, 3 failed (QmlBackend::pcControllersSetUp)
            page.setUpFailed = result === 3;
            page.setUpNote = result === 1 ? qsTr("Set up. Restart the computer, then the players' controllers work.")
                : result === 2 ? qsTr("Not set up: the question was answered with no.")
                : result === 3 ? why : "";
            if (page.thisPc)
                page.thisPc.refresh();
        }
    }

    /** For a link to another page: the settings window does it (SettingsView.openPage). */
    function openPage(key, rowTitle, byKeys) {
        for (let p = page.parent; p; p = p.parent) {
            if (typeof p.openPage === "function") {
                p.openPage(key, rowTitle, byKeys);
                return;
            }
        }
    }

    /** "2026-11-26T20:15:00" as people say it. */
    function when(iso) {
        if (!iso)
            return qsTr("never");
        const d = new Date(iso);
        return isNaN(d.getTime()) ? iso : d.toLocaleDateString(Qt.locale(), Locale.ShortFormat);
    }

    C.SettingsGroup {
        title: qsTr("This computer")

        C.SettingsRow {
            title: qsTr("Use this computer as a game computer")
            subtitle: !page.thisPc || !page.thisPc.available ? qsTr("controltogether-host, the game computer, does not come with this copy of the app.")
                      : !page.known ? qsTr("Asking controltogether-host…")
                      : page.on && page.runs ? qsTr("On. It runs in the background, also when this app is closed, and starts with your login. Your other computers show it on their start page.")
                      : page.on ? qsTr("On, but it does not run right now. It starts with your next login, or switch it off and on.")
                      : qsTr("Your other computers find it on their start page and pair with a PIN that shows here. It runs in the background, also when this app is closed.")
            keywords: qsTr("game computer controltogether-host psrpt-host steam deck pc host play on this computer service")
            textMinimum: 200

            C.Toggle {
                Accessible.name: qsTr("Use this computer as a game computer")
                enabled: !!page.thisPc && page.thisPc.available && page.known && !page.thisPc.busy
                checked: page.on
                onToggled: page.thisPc.setEnabled(checked)
            }
        }

        C.SettingsRow {
            visible: !!page.thisPc && page.thisPc.message.length > 0
            sub: true
            title: page.thisPc && page.thisPc.busy ? qsTr("Working on it…") : qsTr("What controltogether-host says")
            subtitle: page.thisPc ? page.thisPc.message : ""
            textMinimum: 200
        }

        C.SettingsRow {
            visible: page.known
            sub: true
            title: qsTr("Its name on your other computers")
            subtitle: (page.status.name || "") + (page.status.version ? " · controltogether-host " + page.status.version : "")
            textMinimum: 200
        }
    }

    C.SettingsGroup {
        visible: page.known
        title: qsTr("What it can do here")

        C.SettingsRow {
            title: qsTr("Its picture and sound")
            subtitle: (page.status.picture || "").length === 0 ? qsTr("Possible: the others see this screen and hear this computer.")
                                                               : page.status.picture
            keywords: qsTr("picture screen capture recording permission")
            textMinimum: 200

            C.PillButton {
                visible: (page.status.picture || "").length > 0 && Qt.platform.os === "osx"
                small: true
                iconName: "shield"
                text: qsTr("Permissions")
                onClicked: page.openPage("permissions", "", false)
            }
        }

        C.SettingsRow {
            title: qsTr("Controllers for the players")
            subtitle: page.status.controllersOnMac ? qsTr("None on a Mac: macOS lets no program add game controllers, so the others watch.")
                      : (page.status.controllers || "").length === 0 ? qsTr("Possible: up to four players, each with a controller of their own.")
                      : page.status.controllers
            keywords: qsTr("controllers vigembus uinput driver players")
            textMinimum: 200

            // Windows: the driver's setup that comes with the app; Linux: the rule, asking for the password
            C.PillButton {
                visible: page.padsMissing && !!page.status.controllersSetUp
                enabled: !page.settingUp
                small: true
                iconName: "gamepad"
                text: page.settingUp ? qsTr("Setting up…") : qsTr("Set up")
                onClicked: {
                    page.settingUp = true;
                    page.setUpNote = "";
                    Chiaki.pcSetUpControllers();
                }
            }

            C.PillButton {
                visible: page.showCommand
                small: true
                iconName: "copy"
                text: qsTr("Copy the command")
                onClicked: page.thisPc.copy(page.status.controllersFix)
            }
        }

        C.SettingsRow {
            visible: !!page.setUpNote
            sub: true
            title: page.setUpFailed ? qsTr("Not set up") : qsTr("Controllers")
            subtitle: page.setUpNote
            textMinimum: 200
        }

        C.SettingsRow {
            visible: page.showCommand
            sub: true
            title: qsTr("To allow them")
            subtitle: qsTr("Run this once in a terminal: %1").arg(page.status.controllersFix || "")
            textMinimum: 200
        }
    }

    C.SettingsGroup {
        visible: page.known && (page.on || page.apps.length > 0)
        title: qsTr("Paired apps")

        C.SettingsRow {
            visible: page.apps.length === 0
            title: qsTr("No app paired yet")
            subtitle: qsTr("On your other computer, choose this one on the start page and Pair: the PIN shows here on the screen.")
            textMinimum: 200
        }

        Repeater {
            model: page.apps

            C.SettingsRow {
                required property var modelData
                required property int index
                title: modelData.name || qsTr("An app")
                subtitle: qsTr("Paired %1 · last played %2").arg(page.when(modelData.paired)).arg(page.when(modelData.lastSeen))
                textMinimum: 200

                C.PillButton {
                    small: true
                    iconName: "trash"
                    text: qsTr("Remove")
                    enabled: !page.thisPc.busy
                    onClicked: root.showConfirmDialog(qsTr("Remove %1?").arg(modelData.name || qsTr("this app")),
                        qsTr("It can no longer play on this computer, until it pairs again with a new PIN."),
                        () => page.thisPc.removeApp(index), null,
                        { kind: "danger", icon: "remove-person", kicker: qsTr("Game computer"), yes: qsTr("Remove"), no: qsTr("Cancel") })
                }
            }
        }
    }

    C.SettingsGroup {
        visible: page.known
        title: qsTr("Updates")

        C.SettingsRow {
            title: qsTr("Updates itself")
            subtitle: page.status.updatesItself
                      ? qsTr("It looks for a newer version every 6 hours, and updates when nobody plays on it.")
                      : (page.status.updatesWhyNot || qsTr("It comes with the app: updating the app updates it."))
            keywords: qsTr("update controltogether-host psrpt-host version automatic")
            textMinimum: 200

            C.Toggle {
                visible: !!page.status.updatesItself
                Accessible.name: qsTr("Updates itself")
                enabled: !page.thisPc.busy
                checked: !!page.status.updates
                onToggled: page.thisPc.setUpdates(checked)
            }
        }
    }

    // Playing on a game computer from this app (docs/game-computer.md): its picture and screen
    C.SettingsGroup {
        title: qsTr("Playing on a game computer")

        C.SettingsRow {
            title: qsTr("Video codec")
            subtitle: Chiaki.settings.gameComputerCodec === 3
                      ? qsTr("AV1 where its graphics card encodes it and this computer decodes it. With friends in your room HEVC instead: their apps and browsers decode H.264 and HEVC.")
                      : Chiaki.settings.gameComputerCodec === 2
                      ? qsTr("HEVC where its graphics card encodes it: sharper than H.264 at the same bit rate.")
                      : Chiaki.settings.gameComputerCodec === 1
                      ? qsTr("H.264 always, as before: every computer and phone decodes it.")
                      : qsTr("HEVC or AV1 where both computers can, else H.264. AV1 only while you play alone.")
            keywords: qsTr("h264 h265 hevc av1 codec game computer picture")
            textMinimum: 200

            C.Segmented {
                // Chiaki.settings.gameComputerCodec: 0 Automatic, 1 H.264, 2 HEVC, 3 AV1
                Accessible.name: qsTr("Video codec of a game computer")
                model: [qsTr("Automatic"), "H.264", "HEVC", "AV1"]
                currentIndex: Chiaki.settings.gameComputerCodec
                onActivated: (index) => Chiaki.settings.gameComputerCodec = index
            }
        }

        C.SettingsRow {
            title: qsTr("HDR")
            subtitle: Chiaki.settings.rendererBackend === 1
                      ? qsTr("Needs the Vulkan renderer (Settings, Picture).")
                      : Chiaki.settings.gameComputerCodec === 1
                      ? qsTr("Needs HEVC or AV1.")
                      : qsTr("HDR10 where its screen shows HDR and it captures it: a Mac with Apple silicon so far. Elsewhere the picture stays SDR.")
            keywords: qsTr("hdr hdr10 pq bt.2020 game computer")
            textMinimum: 200
            switchItem: gcHdr

            C.Toggle {
                id: gcHdr
                Accessible.name: qsTr("HDR from a game computer")
                enabled: Chiaki.settings.rendererBackend !== 1 && Chiaki.settings.gameComputerCodec !== 1
                checked: Chiaki.settings.gameComputerHdr
                onToggled: Chiaki.settings.gameComputerHdr = checked
            }
        }

        C.SettingsRow {
            title: qsTr("Match its screen to this one")
            subtitle: qsTr("Its screen gets your picture's height and frame rate while you play, and goes back after. Not in Steam's Game Mode, where Steam sets the screen.")
            keywords: qsTr("resolution refresh rate display mode match screen game computer")
            textMinimum: 200
            switchItem: gcMatch

            C.Toggle {
                id: gcMatch
                Accessible.name: qsTr("Match its screen to this one")
                checked: Chiaki.settings.gameComputerMatchScreen
                onToggled: Chiaki.settings.gameComputerMatchScreen = checked
            }
        }

        C.SettingsRow {
            title: qsTr("Your microphone")
            subtitle: qsTr("The microphone button of the stream sends it there, as “ControlTogether microphone” for its games, Steam and Discord. On Linux and SteamOS; Windows and macOS have no such microphone without a driver for it.")
            keywords: qsTr("microphone mic voice game computer steam discord")
            textMinimum: 200
        }
    }

    C.SettingsGroup {
        visible: !!page.thisPc && page.thisPc.available
        title: qsTr("Found by your other computers")

        C.SettingsRow {
            title: qsTr("Say that the app is open here")
            subtitle: (page.thisPc && page.thisPc.system === "linux"
                       ? qsTr("While this computer is no game computer, your other computers see that the app is open here, and how to make it one.")
                       : qsTr("While this computer is no game computer, your other computers see that the app is open here, and how to make it one. Your firewall may ask about it once."))
                      + (page.thisPc && page.thisPc.answering ? " " + qsTr("Answering now.") : "")
            keywords: qsTr("found discovery network answer search other computers")
            textMinimum: 200

            C.Toggle {
                Accessible.name: qsTr("Say that the app is open here")
                checked: !!page.thisPc && page.thisPc.answerSearches
                onToggled: page.thisPc.answerSearches = checked
            }
        }

        C.SettingsRow {
            sub: true
            title: qsTr("Without the app")
            subtitle: qsTr("On SteamOS and Linux, one command in a terminal (on a Steam Deck: Konsole) makes a computer a game computer without the app: %1").arg(page.thisPc ? page.thisPc.installCommand : "")
            textMinimum: 200

            C.PillButton {
                small: true
                iconName: "copy"
                text: qsTr("Copy the command")
                onClicked: page.thisPc.copy(page.thisPc.installCommand)
            }
        }
    }
}

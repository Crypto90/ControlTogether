import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "../controls" as C

// Supporter: the key a supporter gets on Ko-fi and what it brings (docs/supporters.md). The app
// itself stays whole and free without one: a key adds the project's relay, a room link of one's
// own, the heart next to one's name and the scene packs. The key is checked here, in the app,
// with the project's public key; nothing is sent anywhere to check it.
C.SettingsPage {
    id: page
    title: qsTr("Supporter")
    description: qsTr("Support the project on Ko-fi and get a supporter key: the extras below, while the app stays free for everybody.")

    readonly property var status: Chiaki.settings.supporterStatus || ({})
    readonly property bool valid: !!status.valid
    /** What the server said about the name typed last: "", "free", "yours", "taken" or an error. */
    property string nameState: ""
    property string nameError: ""

    Connections {
        target: Chiaki.settings
        function onSupporterRoomChecked(name, free, yours, error) {
            if (name !== roomField.text.trim().toLowerCase())
                return;
            page.nameError = error;
            page.nameState = error ? "error" : yours ? "yours" : free ? "free" : "taken";
            // Free or already one's own: it is taken from here on, written as typed ("Nico" for the link "nico")
            if (!error && (free || yours))
                Chiaki.settings.supporterRoomName = roomField.text.trim();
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

    /** What a supporter gets: each with a title and a line, as the app's options read. */
    readonly property var perks: [
        { icon: "heart", title: qsTr("A heart next to your name"), text: qsTr("In every session you host or join, for everybody to see.") },
        { icon: "globe", title: qsTr("Your rooms first"), text: qsTr("Your public rooms come first in the room list, with a heart, in the app and in web browsers.") },
        { icon: "wifi", title: qsTr("The project's relay"), text: qsTr("When your upload is too small for all your friends, or their routers cannot reach yours: on the Host page, under Relay.") },
        { icon: "link", title: qsTr("A room link of your own"), text: qsTr("One address that always leads to the session you host, whatever invite it has. Below.") },
        { icon: "broadcast", title: qsTr("Your room link in your stream"), text: qsTr("Play with us and the other scenes show your room link with its QR code: viewers scan it and land in your session.") },
        { icon: "layers", title: qsTr("Every look, and a new one every week"), text: qsTr("Colours, a background and music of their own, in your stream and in OBS: Settings › Stream scenes › Look. They work while you're a supporter, and new ones come to supporters first; a look bought on its own stays yours for good.") },
        { icon: "gamepad", title: qsTr("Every controller skin"), text: qsTr("Everybody in your sessions sees your controller in the skin you choose, on their game picture, in their stream and in OBS: Settings › Controller skins. A skin bought on its own stays yours for good.") },
        { icon: "eye", title: qsTr("The app's name off your scenes"), text: qsTr("If you like: Settings › Stream scenes › Look.") },
        { icon: "people", title: qsTr("Credits and a say"), text: qsTr("Your name in the credits if you like, and polls about what comes next, on Ko-fi.") }
    ]

    C.SettingsGroup {
        title: qsTr("Your supporter key")

        C.SettingsRow {
            visible: !Chiaki.settings.supporterAvailable
            title: qsTr("Not in this build")
            subtitle: qsTr("This build of the app knows no supporter keys. The project's own builds do.")
        }

        // The key, or the code from the e-mail of a membership in its place (redeemed for the key)
        C.SettingsRow {
            readonly property bool here: Chiaki.settings.codeWhere === "supporter"
            visible: !!Chiaki.settings.supporterAvailable
            title: qsTr("Key")
            subtitle: here && Chiaki.settings.codeBusy ? qsTr("Redeeming the code…")
                    : here && Chiaki.settings.codeNote.length > 0 ? Chiaki.settings.codeNote
                    : page.status.text ? page.status.text
                    : qsTr("Enter the code from the e-mail of your Ko-fi membership, or paste a key you were given. A key starts with psrpt-s1.")
            keywords: qsTr("supporter key code redeem ko-fi support donate thanks membership")
            textMinimum: 150

            C.Field {
                id: keyField
                Layout.preferredWidth: 360
                Layout.fillWidth: true
                Accessible.name: qsTr("Supporter key or code")
                hint: qsTr("psrpt-s1.… or ABCD-EFGH-JKLM-NPQR")
                echoMode: activeFocus || Chiaki.settings.isShopCode(text) ? TextInput.Normal : TextInput.Password
                text: Chiaki.settings.supporterKey
                onEditingFinished: Chiaki.settings.supporterKey = text
            }
        }

        // The membership's code just entered is in use on all its computers: moved here with the order's e-mail address
        MoveCodeRow {
            where: "supporter"
        }

        C.SettingsRow {
            visible: !!Chiaki.settings.supporterAvailable && !page.valid
            title: qsTr("Get a key")
            subtitle: qsTr("Unlock everything for as long as your membership on Ko-fi runs, from 4 € a month (Supporter, Streamer or Venue), or for a year with 40 € at once. A code comes by e-mail right away: enter it above, and your key renews by itself while you are a member.")
            textMinimum: 150

            // The memberships side by side, in the shop (its "Everything, every week")
            C.PillButton {
                small: true
                kind: "primary"
                iconName: "heart"
                text: qsTr("See the memberships")
                onClicked: {
                    if (typeof root !== "undefined" && root.showShop)
                        root.showShop("", "memberships");
                    else
                        Qt.openUrlExternally("https://ko-fi.com/crypto90/tiers");
                }
            }
        }
    }

    C.SettingsGroup {
        title: qsTr("What you get")
        note: page.valid ? qsTr("All of it, until %1").arg(page.status.until || "") : ""

        Repeater {
            model: page.perks

            C.SettingsRow {
                required property var modelData
                image: C.Theme.iconBase + modelData.icon + ".svg"
                title: modelData.title
                subtitle: modelData.text
                opacity: page.valid || !Chiaki.settings.supporterAvailable ? 1 : 0.75
            }
        }
    }

    // Codes bought on Ko-fi, for looks, controller skins and memberships alike
    BoughtGroup {}

    C.SettingsGroup {
        visible: !!Chiaki.settings.supporterAvailable
        title: qsTr("Your room link")
        note: page.valid ? "" : qsTr("With a supporter key")

        C.SettingsRow {
            title: qsTr("Name")
            subtitle: page.nameState === "free" ? qsTr("Yours now. Your app keeps it pointing at the session you host.")
                    : page.nameState === "yours" ? qsTr("Already yours.")
                    : page.nameState === "taken" ? qsTr("Somebody else has this name. Try another one.")
                    : page.nameState === "error" ? page.nameError
                    : qsTr("3 to 24 of a–z, 0–9 and -, with capitals as you like them in your room's previews; the link itself is in small letters. Whoever has the link can join like with an invite; with Ask to join (Host page, Who gets in) you let each one in.")
            keywords: qsTr("room link name vanity address own permanent")
            textMinimum: 150
            enabled: page.valid

            C.Field {
                id: roomField
                Layout.preferredWidth: 220
                Accessible.name: qsTr("Room link name")
                hint: qsTr("YourName")
                validator: RegularExpressionValidator { regularExpression: /[A-Za-z0-9-]{0,24}/ }
                text: Chiaki.settings.supporterRoomName
                onTextEdited: page.nameState = ""
                onEditingFinished: {
                    const typed = text.trim();
                    if (typed.length === 0)
                        Chiaki.settings.supporterRoomName = "";
                    else if (typed !== Chiaki.settings.supporterRoomName || page.nameState === "")
                        Chiaki.settings.checkSupporterRoomName(typed.toLowerCase());
                }
            }
        }

        C.SettingsRow {
            visible: (Chiaki.settings.supporterRoomLink || "").length > 0
            title: Chiaki.settings.supporterRoomLink || ""
            subtitle: qsTr("Leads to the session you host right now; while you host none, it says so.")
            textMinimum: 150

            C.PillButton {
                id: copyButton
                small: true
                iconName: copied.running ? "check" : "copy"
                text: copied.running ? qsTr("Copied") : qsTr("Copy")
                onClicked: {
                    Chiaki.settings.copySupporterRoomLink();
                    copied.restart();
                }

                Timer {
                    id: copied
                    interval: 1500
                }
            }
        }
    }
}

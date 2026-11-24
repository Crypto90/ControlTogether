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
            // Free or already one's own: it is taken from here on
            if (!error && (free || yours))
                Chiaki.settings.supporterRoomName = name;
        }
    }

    /** What a supporter gets: each with a title and a line, as the app's options read. */
    readonly property var perks: [
        { icon: "heart", title: qsTr("A heart next to your name"), text: qsTr("In every session you host or join, for everybody to see.") },
        { icon: "wifi", title: qsTr("The project's relay"), text: qsTr("When your upload is too small for all your friends: Settings › Network & invites › Relay.") },
        { icon: "link", title: qsTr("A room link of your own"), text: qsTr("One address that always leads to the session you host, whatever invite it has. Below.") },
        { icon: "layers", title: qsTr("Every look for your stream scenes"), text: qsTr("Colours, a background and music of their own, in your stream and in OBS: Settings › Stream scenes › Look. Each one can also be bought on its own.") },
        { icon: "people", title: qsTr("Credits and a say"), text: qsTr("Your name in the credits if you like, and polls about what comes next, on Ko-fi.") }
    ]

    C.SettingsGroup {
        title: qsTr("Your supporter key")

        C.SettingsRow {
            visible: !Chiaki.settings.supporterAvailable
            title: qsTr("Not in this build")
            subtitle: qsTr("This build of the app knows no supporter keys. The project's own builds do.")
        }

        C.SettingsRow {
            visible: !!Chiaki.settings.supporterAvailable
            title: qsTr("Key")
            subtitle: page.status.text ? page.status.text : qsTr("Paste the key you got with your support. It starts with psrpt-s1.")
            keywords: qsTr("supporter key ko-fi support donate thanks")
            textMinimum: 150

            C.Field {
                Layout.preferredWidth: 360
                Layout.fillWidth: true
                Accessible.name: qsTr("Supporter key")
                hint: qsTr("psrpt-s1.…")
                echoMode: activeFocus ? TextInput.Normal : TextInput.Password
                text: Chiaki.settings.supporterKey
                onEditingFinished: Chiaki.settings.supporterKey = text
            }
        }

        C.SettingsRow {
            visible: !!Chiaki.settings.supporterAvailable && !page.valid
            title: qsTr("Get a key")
            subtitle: qsTr("Support the project monthly on Ko-fi; your key comes with the thank-you message.")
            textMinimum: 150

            C.PillButton {
                small: true
                kind: "primary"
                iconName: "heart"
                text: qsTr("Support on Ko-fi")
                onClicked: Qt.openUrlExternally("https://ko-fi.com/crypto90")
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
                    : qsTr("3 to 24 of a–z, 0–9 and -. Whoever has the link can join like with an invite; with Ask to join you let each one in.")
            keywords: qsTr("room link name vanity address own permanent")
            textMinimum: 150
            enabled: page.valid

            C.Field {
                id: roomField
                Layout.preferredWidth: 220
                Accessible.name: qsTr("Room link name")
                hint: qsTr("yourname")
                validator: RegularExpressionValidator { regularExpression: /[a-z0-9-]{0,24}/ }
                text: Chiaki.settings.supporterRoomName
                onTextEdited: page.nameState = ""
                onEditingFinished: {
                    const name = text.trim().toLowerCase();
                    if (name.length === 0)
                        Chiaki.settings.supporterRoomName = "";
                    else if (name !== Chiaki.settings.supporterRoomName || page.nameState === "")
                        Chiaki.settings.checkSupporterRoomName(name);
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

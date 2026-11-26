import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C

// Controller skins (docs/controller-skins.md): how one's own controller looks to everybody in a
// session, on their game picture, in their stream and in OBS: a free colour, or a skin of the
// project's. Skins come with a supporter key (all of them), or bought on Ko-fi on their own, with
// their look, or as skins to choose (a code's credits). The skins are drawn from their files.
C.SettingsPage {
    id: page
    title: qsTr("Controller skins")
    description: qsTr("How your controller looks to everybody in your sessions: on their game picture, in their stream and in OBS. A free colour, or one of the project's skins.")

    readonly property QtObject skins: Chiaki.skins
    readonly property var list: skins ? skins.skins : []
    readonly property var shown: skins ? skins.shown : ({})
    readonly property string mine: skins ? skins.mine : ""
    readonly property bool supporter: skins ? skins.supporter : false
    readonly property var credits: skins ? skins.credits : []
    readonly property var colours: skins ? skins.colours : []
    /** The skins by id, for names. */
    readonly property var byId: {
        const out = {};
        for (const s of page.list)
            out[s.id] = s;
        return out;
    }
    /** The families, as the shop has them. */
    readonly property var families: [
        { key: "look", title: qsTr("From our looks"), note: qsTr("Each in the spirit of one of our stream looks, and out on the same day as its look. A look does not include its skin; its item on Ko-fi has it as an option.") },
        { key: "classic", title: qsTr("Inspired by classics"), note: qsTr("Real controllers and colours of their time, never copied: our own names, no logos.") },
        { key: "own", title: qsTr("Our own"), note: qsTr("Materials no controller is made of.") }
    ]

    Component.onCompleted: if (page.skins) page.skins.refresh()

    /** For a link to another page: the settings window does it (SettingsView.openPage). */
    function openPage(key, rowTitle, byKeys) {
        for (let p = page.parent; p; p = p.parent) {
            if (typeof p.openPage === "function") {
                p.openPage(key, rowTitle, byKeys);
                return;
            }
        }
    }

    function colourName(c) {
        return c === "PS5" ? qsTr("White") : String(c).replace("PS5 (", "").replace(")", "");
    }

    /** How a skin not one's own can be had, in words. */
    function howToGet(skin) {
        return skin.family === "look"
            ? qsTr("Included for supporters, or buy it on its own or with its look.")
            : qsTr("Included for supporters, or buy it on its own.");
    }

    component SkinCard: Rectangle {
        id: card
        required property var modelData
        readonly property bool owned: !!modelData.owned
        readonly property bool chosen: page.mine === "skin:" + modelData.id
        readonly property bool here: (modelData.store || "").length > 0
        width: 218
        height: cardColumn.implicitHeight + 20
        radius: 14
        color: "#0c0a1d"
        border.width: chosen ? 3 : 1
        border.color: chosen ? C.Theme.focus : C.Theme.lineStrong

        ColumnLayout {
            id: cardColumn
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                margins: 10
            }
            spacing: 6

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 152

                C.SkinPad {
                    anchors.centerIn: parent
                    visible: card.here
                    store: card.modelData.store || ""
                    shape: "ds"
                    factor: 0.245
                    opacity: card.owned ? 1 : 0.85
                }

                Text {
                    anchors.centerIn: parent
                    visible: !card.here
                    color: C.Theme.textDim
                    font.pixelSize: 12
                    text: qsTr("Fetching…")
                }
            }

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                font.pixelSize: 15
                font.weight: Font.Bold
                color: C.Theme.text
                elide: Text.ElideRight
                text: card.modelData.name
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: C.Theme.textSoft
                text: card.chosen ? qsTr("Yours, and what everybody sees.")
                      : card.owned ? (page.supporter ? qsTr("Included for you as a supporter.") : qsTr("Yours for good."))
                      : page.howToGet(card.modelData)
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6

                C.PillButton {
                    visible: card.owned && !card.chosen
                    small: true
                    iconName: "check"
                    text: qsTr("Use")
                    enabled: card.here
                    onClicked: page.skins.mine = "skin:" + card.modelData.id
                }

                // Skins to choose: one credit, for good, after asking
                C.PillButton {
                    visible: !card.owned && page.credits.length > 0 && !page.supporter
                    small: true
                    kind: "primary"
                    iconName: "plus"
                    text: qsTr("Choose")
                    enabled: !page.skins.busy
                    onClicked: root.showConfirmDialog(qsTr("Choose %1?").arg(card.modelData.name),
                        qsTr("It takes one of the skins to choose of your code ending in %1, and becomes yours for good, on all the computers of that code. This can't be changed.").arg(page.credits[0].code),
                        () => page.skins.choose(page.credits[0].code, card.modelData.id))
                }

                C.PillButton {
                    visible: !card.owned
                    small: true
                    iconName: "heart"
                    text: qsTr("On Ko-fi")
                    onClicked: Qt.openUrlExternally(card.modelData.kofi ? "https://ko-fi.com/s/" + card.modelData.kofi : "https://ko-fi.com/crypto90/shop")
                }
            }
        }
    }

    C.SettingsGroup {
        title: qsTr("Your controller")

        C.SettingsRow {
            title: page.shown.kind === "skin" ? (page.byId[page.shown.skin] || {}).name || qsTr("Your skin")
                   : page.shown.kind === "colour" ? qsTr("%1, a free colour").arg(page.colourName(page.shown.colour))
                   : qsTr("As each of them chooses")
            subtitle: page.shown.kind === "none"
                      ? qsTr("Everybody sees your controller in the colour they chose for themselves, as before. Choose a colour or a skin, and they see yours, on 0.8.1 and newer.")
                      : qsTr("Everybody in your sessions sees it on the shape of the controller you hold: on their game picture, in their stream and in OBS, on 0.8.1 and newer.")
            keywords: qsTr("controller skin look colour own everybody sees")
            textMinimum: 220

            C.PlayerPad {
                player: ({ look: page.shown.kind === "skin" ? "skin" : page.shown.kind === "colour" ? "colour" : "",
                           skin: page.shown.store || "", lookColour: page.shown.colour || "", controller: 1 })
                colours: page.colours
                factor: 0.22
            }
        }

        C.SettingsRow {
            title: qsTr("A free colour")
            subtitle: qsTr("Free for everybody. Or choose a skin below.")
            keywords: qsTr("free colour color white black controller")
            textMinimum: 220

            C.Dropdown {
                readonly property var values: [""].concat(page.colours.map((c) => "colour:" + c))
                Accessible.name: qsTr("A free colour")
                model: [qsTr("None: as each of them chooses")].concat(page.colours.map((c) => page.colourName(c)))
                currentIndex: Math.max(0, values.indexOf(page.mine.startsWith("skin:") ? "" : page.mine))
                onActivated: (index) => page.skins.mine = values[index]
            }
        }

        C.SettingsRow {
            visible: (page.skins ? page.skins.problem : "").length > 0 || (page.skins ? page.skins.note : "").length > 0
            sub: true
            title: page.skins && page.skins.problem ? qsTr("Not all skins are here") : qsTr("Done")
            subtitle: page.skins ? (page.skins.problem || page.skins.note) : ""
            textMinimum: 220

            C.PillButton {
                visible: page.skins && page.skins.problem.length > 0
                small: true
                iconName: "refresh"
                text: qsTr("Try again")
                onClicked: page.skins.refresh()
            }
        }
    }

    C.SettingsGroup {
        visible: page.credits.length > 0 && !page.supporter
        title: qsTr("Skins to choose")

        Repeater {
            model: page.credits

            C.SettingsRow {
                required property var modelData
                title: qsTr("%n skin(s) to choose", "", modelData.left)
                subtitle: qsTr("From your code ending in %1. Choose them one by one, any time, from the skins below that are not yours yet. A choice is for good.").arg(modelData.code)
                keywords: qsTr("choose skins credits pack code")
                textMinimum: 220
            }
        }
    }

    C.SettingsGroup {
        visible: page.supporter
        title: qsTr("Every skin is yours")

        C.SettingsRow {
            title: qsTr("Thank you for your support")
            subtitle: qsTr("With your supporter key every skin is yours, also the new ones, while you are a supporter.")
            textMinimum: 220
        }
    }

    Repeater {
        model: page.families

        C.SettingsGroup {
            id: familyGroup
            required property var modelData
            readonly property var members: page.list.filter((s) => (s.family || "own") === familyGroup.modelData.key)
            visible: members.length > 0
            title: modelData.title
            note: modelData.note

            Flow {
                Layout.fillWidth: true
                Layout.margins: 14
                spacing: 12

                Repeater {
                    model: familyGroup.members

                    SkinCard {}
                }
            }
        }
    }

    C.SettingsGroup {
        title: qsTr("Bought on Ko-fi")

        C.SettingsRow {
            title: qsTr("Redeem a code")
            subtitle: qsTr("Bought a skin, a look with its skin, or skins to choose? Enter the code from the e-mail of your order under Settings › Supporter › Bought on Ko-fi.")
            keywords: qsTr("redeem code ko-fi bought buy purchase skin")
            textMinimum: 220

            C.TextLink {
                text: qsTr("Redeem a code")
                iconName: "chevron-right"
                onClicked: page.openPage("supporter", qsTr("Redeem a code"), false)
            }
        }
    }
}

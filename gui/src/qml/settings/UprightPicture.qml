import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C
import "../scenes" as Scenes

// The settings of the live stream's upright picture (StreamingPage.qml): a phone that shows it as it will be, its
// three layouts as small pictures, and what goes into it.
GridLayout {
    id: up

    readonly property var values: Chiaki.live.values
    readonly property bool beside: width >= 620
    readonly property bool gameOnly: values.upright_layout === "game"

    function set(key, value) {
        Chiaki.live.set(key, value);
    }

    /** The alerts that show on this picture, by name: chosen on the Alerts page, for each kind. */
    readonly property var alertNames: {
        const names = [];
        const values = Chiaki.alerts ? Chiaki.alerts.values : ({});
        for (const k of Chiaki.alerts ? Chiaki.alerts.kinds : []) {
            const where = values[k.id + "_where"];
            if (values[k.id + "_on"] && (where === "upright" || where === "both"))
                names.push(k.name);
        }
        return names;
    }
    function openPage(key) {
        for (let p = up.parent; p; p = p.parent) {
            if (typeof p.openPage === "function") {
                p.openPage(key, "", false);
                return;
            }
        }
    }

    columns: beside ? 2 : 1
    columnSpacing: 20
    rowSpacing: 16

    ColumnLayout {
        Layout.alignment: Qt.AlignTop | Qt.AlignHCenter
        Layout.preferredWidth: 250
        Layout.maximumWidth: 250
        spacing: 8

        Scenes.UprightPreview {
            id: phone
            Layout.preferredWidth: 250
            Layout.preferredHeight: height
            width: 250
            Accessible.name: qsTr("The upright picture as it will be")
            onMoved: (x, y) => {
                up.set("upright_x", x);
                up.set("upright_y", y);
            }
        }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            color: C.Theme.textDim
            font.pixelSize: 12
            text: (phone.draggable ? qsTr("Drag the game to choose the part that shows.") + " " : "")
                + qsTr("Shaded: about where these apps put their name, chat and buttons.")
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Repeater {
                id: layouts
                model: [{ id: "friends", name: qsTr("Friends"), line: qsTr("Everybody above, the game below") },
                        { id: "whole", name: qsTr("Whole game"), line: qsTr("All of the game, everybody above") },
                        { id: "game", name: qsTr("Game only"), line: qsTr("The game fills the picture") }]

                QQC.AbstractButton {
                    id: choice
                    required property var modelData
                    required property int index
                    readonly property bool chosen: (up.values.upright_layout || "friends") === modelData.id
                    Layout.fillWidth: true
                    Layout.preferredWidth: 100
                    Layout.fillHeight: true
                    implicitHeight: inside.implicitHeight + 24
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData.name
                    Accessible.description: modelData.line
                    Accessible.checked: chosen
                    onClicked: up.set("upright_layout", modelData.id)
                    Keys.onPressed: (event) => C.FocusChain.handle(choice, event)

                    background: Rectangle {
                        radius: 18
                        color: choice.chosen ? Qt.rgba(140 / 255, 82 / 255, 1, 0.2) : choice.hovered ? C.Theme.cardHigh : C.Theme.card
                        border.width: choice.visualFocus ? 2 : 1
                        border.color: choice.visualFocus ? C.Theme.focus : choice.chosen ? C.Theme.nameFrom : C.Theme.line
                    }

                    contentItem: Item {
                        implicitHeight: inside.implicitHeight

                        Column {
                            id: inside
                            anchors.top: parent.top
                            anchors.topMargin: 12
                            x: 12
                            width: parent.width - 24
                            spacing: 4

                            Scenes.UprightPreview {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 62
                                radius: 7
                                onlyLayout: choice.modelData.id
                            }

                            Item {
                                width: 1
                                height: 4
                            }

                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                textFormat: Text.PlainText
                                text: choice.modelData.name
                                color: C.Theme.text
                                font.pixelSize: 14
                                font.weight: Font.ExtraBold
                            }

                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                textFormat: Text.PlainText
                                text: choice.modelData.line
                                color: C.Theme.textDim
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }
        }

        C.SettingsGroup {
            C.SettingsRow {
                visible: up.values.upright_layout !== "whole"
                title: qsTr("Which part of the game")
                subtitle: qsTr("Left or right. Only a part of a wide game fits.")
                keywords: qsTr("upright vertical crop cut pan")
                textMinimum: 150

                C.ValueSlider {
                    Layout.preferredWidth: 150
                    valueWidth: 0
                    Accessible.name: qsTr("Which part of the game")
                    from: 0
                    to: 100
                    stepSize: 1
                    value: up.values.upright_x === undefined ? 50 : up.values.upright_x
                    onMoved: up.set("upright_x", Math.round(value))
                }
            }

            C.SettingsRow {
                visible: up.values.upright_layout !== "whole"
                title: qsTr("How close")
                keywords: qsTr("upright vertical zoom")
                textMinimum: 150

                C.ValueSlider {
                    Layout.preferredWidth: 150
                    valueWidth: 48
                    Accessible.name: qsTr("How close")
                    from: 100
                    to: 200
                    stepSize: 5
                    snapMode: QQC.Slider.SnapAlways
                    value: up.values.upright_zoom || 100
                    valueText: qsTr("%1 %").arg(Math.round(value))
                    onMoved: up.set("upright_zoom", Math.round(value))
                }
            }

            Repeater {
                model: [{ key: "upright_webcams", people: true, title: qsTr("Webcams"), line: qsTr("Everybody's, without who asked to be left out of streams. A picture for who has none.") },
                        { key: "upright_controllers", people: true, title: qsTr("Controllers"), line: qsTr("With every press.") },
                        { key: "upright_queue", people: false, title: qsTr("Viewer queue"), line: qsTr("How to get in line, while your queue is on.") },
                        { key: "upright_chat", people: false, title: qsTr("Chat"), line: qsTr("What your viewers write, the last messages.") },
                        { key: "upright_clear", people: false, title: qsTr("Keep clear of the apps' buttons"), line: qsTr("Faces, alerts and the queue stay out of the shaded parts.") }]

                C.SettingsRow {
                    id: line
                    required property var modelData
                    visible: !modelData.people || !up.gameOnly
                    title: modelData.title
                    subtitle: modelData.line
                    keywords: qsTr("upright vertical picture tiktok shorts")
                    textMinimum: 150
                    switchItem: toggle

                    C.Toggle {
                        id: toggle
                        Accessible.name: line.title
                        checked: up.values[line.modelData.key] !== false
                        onToggled: up.set(line.modelData.key, checked)
                    }
                }
            }

            C.SettingsRow {
                title: qsTr("Alerts")
                subtitle: up.alertNames.length === 0 ? qsTr("None shows here, they are on the wide picture. Each kind has its choice under Alerts.")
                          : up.alertNames.length > 3 ? qsTr("%1 and %2 more show here, at the top of the game.").arg(up.alertNames.slice(0, 2).join(", ")).arg(up.alertNames.length - 2)
                          : qsTr("%1: shown here, at the top of the game.").arg(up.alertNames.join(", "))
                keywords: qsTr("upright vertical picture alerts twitch tiktok")
                textMinimum: 150

                C.PillButton {
                    small: true
                    text: qsTr("Alerts")
                    onClicked: up.openPage("alerts")
                }
            }
        }
    }
}

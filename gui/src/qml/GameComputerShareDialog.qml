import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import org.streetpea.chiaking

import "controls" as C

// What a game computer shares (docs/game-computer.md): its whole screen, as a console does, or
// one of its windows or screens, from the list it gives.
DialogView {
    id: dialog
    property string gcId
    property string gcName
    /** What it shares now (an empty kind: its whole screen). */
    property var current: ({})
    /** What it has, as it said; null while asking. */
    property var targets: null
    property string error: ""
    /** The choice on this page: -1 the whole screen, else a place in targets. */
    property int choice: -1

    title: qsTr("What %1 shares").arg(gcName)
    buttonText: qsTr("Save")
    buttonEnabled: choice < 0 || (!!targets && choice < targets.length)
    onAccepted: {
        Chiaki.setGameComputerTarget(gcId, choice < 0 ? ({}) : targets[choice]);
        stack.pop();
    }
    Component.onCompleted: Chiaki.requestGameComputerTargets(gcId)

    /** What a window or screen of it is, under its name (as on the Host page for this computer). */
    function line(t) {
        if (t.kind === "screen")
            return qsTr("Whole screen · %1 × %2").arg(t.width).arg(t.height);
        if (t.kind === "node")
            return qsTr("Steam's Game Mode picture, without asking");
        if (t.kind === "virtual")
            return qsTr("An extra screen made for the picture, at its size · what you move onto it, or everything when its TV is off");
        if (t.kind === "portal")
            return qsTr("This desktop asks on its own screen once what to share, then remembers it");
        if (t.kind === "test")
            return qsTr("Moving test picture and a beep, for trying it out");
        if (t.xbox)
            return qsTr("Xbox app · Remote Play or cloud gaming");
        return t.app || "";
    }

    Item {
        id: page

        Connections {
            target: Chiaki

            function onGameComputerTargets(id, list, error) {
                if (id !== dialog.gcId)
                    return;
                dialog.error = error;
                dialog.targets = list;
                // What it shares now, if it still has it
                dialog.choice = -1;
                if (dialog.current && dialog.current.kind) {
                    for (let i = 0; i < list.length; ++i) {
                        const t = list[i];
                        if (t.kind === dialog.current.kind && (t.handle === dialog.current.handle
                                || (t.kind === "window" && t.app && t.app === dialog.current.app))) {
                            dialog.choice = i;
                            break;
                        }
                    }
                }
            }
        }

        C.FormCard {
            title: qsTr("Its picture")
            text: qsTr("A game computer shares its whole screen, as a console does: whatever runs there, Steam Big Picture or a game in full screen. Or one window or screen of it.")
            footnote: dialog.error ? dialog.error
                                   : qsTr("A window of your choice follows it when it moves. It has to be open when you start.")

            ColumnLayout {
                width: Math.min(560, page.width - 80)
                spacing: 4

                C.RadioButton {
                    Layout.fillWidth: true
                    text: qsTr("Its whole screen (as a console)")
                    checked: dialog.choice < 0
                    firstInFocusChain: true
                    onClicked: dialog.choice = -1
                }

                C.Spinner {
                    Layout.alignment: Qt.AlignLeft
                    size: 24
                    visible: dialog.targets === null
                }

                Repeater {
                    model: dialog.targets || []

                    delegate: ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        C.RadioButton {
                            Layout.fillWidth: true
                            text: (modelData.title || modelData.app || qsTr("Window")) + (modelData.game ? "  ·  " + qsTr("game") : "")
                            checked: dialog.choice === index
                            lastInFocusChain: index === (dialog.targets || []).length - 1
                            onClicked: dialog.choice = index
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.leftMargin: 48
                            Layout.bottomMargin: 4
                            visible: text.length > 0
                            elide: Text.ElideRight
                            color: C.Theme.textDim
                            font.pixelSize: 12
                            textFormat: Text.PlainText
                            text: dialog.line(modelData)
                        }
                    }
                }
            }
        }
    }
}

import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "controls" as C

// "Try it with your phone" (phonetry.h): the way a friend comes in, tried alone. A code to scan,
// then what has arrived so far, and in the end that it works, or what helps. What it says comes
// from the library, in the same words as in the apps for phones.
C.ModalDialog {
    id: box
    readonly property var test: Chiaki.phoneTry
    readonly property var card: test && test.card ? test.card : ({})
    readonly property string phase: card.kind || "scan"
    readonly property bool good: phase === "works" || phase === "home"
    readonly property string problem: test ? (test.problem || "") : ""
    /** It works: on to the Host page. */
    signal host()

    size: "wide"
    kind: problem || phase === "failed" || phase === "offline" ? "warning" : good ? "done" : "question"
    kicker: qsTr("Try it with your phone")
    title: problem ? qsTr("This cannot be tried right now") : card.title || qsTr("Be your own first friend")
    iconName: good ? "check" : "gamepad"
    bodyBesideBadge: false
    primaryText: phase === "works" ? qsTr("Host a game…") : phase === "failed" ? qsTr("Try again") : ""
    primaryCloses: phase === "works"
    secondaryText: good ? qsTr("Done") : qsTr("Close")
    tertiaryText: !problem && !good && test && test.link ? copied.running ? qsTr("Copied") : qsTr("Copy the link") : ""
    tertiaryCloses: false

    onAboutToShow: if (test) test.start()
    onClosed: if (test) test.stop()
    onPrimaryChosen: {
        if (phase === "works") {
            box.host();
        } else if (test) {
            // A new room with a new link: the one that failed has said all it can
            test.stop();
            test.start();
        }
    }
    onTertiaryChosen: {
        test.copyLink();
        copied.restart();
    }

    // A session needs the ports, and the screen (createSession() stops the room itself)
    Connections {
        target: Chiaki

        function onSessionChanged() {
            if (Chiaki.session)
                box.close();
        }
    }

    Timer {
        id: copied
        interval: 1500
    }

    GridLayout {
        width: box.bodyWidth
        // Narrow: the code above the words
        columns: box.bodyWidth < 440 ? 1 : 2
        columnSpacing: 22
        rowSpacing: 16

        C.QrCode {
            id: code
            Layout.alignment: Qt.AlignTop | (parent.columns === 1 ? Qt.AlignHCenter : Qt.AlignLeft)
            visible: !box.problem && box.phase !== "failed" && box.phase !== "offline"
            rows: box.test ? box.test.qr : []

            // In: the code has done its work. At home it is scanned once more, without Wi-Fi
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                visible: box.phase === "here" || box.phase === "works"
                color: Qt.rgba(13 / 255, 11 / 255, 32 / 255, 0.88)

                C.Icon {
                    anchors.centerIn: parent
                    iconName: box.good ? "check" : "gamepad"
                    size: 64
                    color: box.good ? C.Theme.good : C.Theme.headingSoft
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            spacing: 12

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                lineHeight: 1.15
                color: C.Theme.textSoft
                font.pixelSize: 14
                text: box.problem || box.card.text || ""
            }

            Repeater {
                model: box.problem ? [] : (box.card.steps || [])

                RowLayout {
                    id: step
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: 10

                    Rectangle {
                        Layout.alignment: Qt.AlignTop
                        implicitWidth: 24
                        implicitHeight: 24
                        radius: 12
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: C.Theme.brandFrom }
                            GradientStop { position: 1; color: C.Theme.brandTo }
                        }

                        Text {
                            anchors.centerIn: parent
                            text: step.index + 1
                            font.pixelSize: 12
                            font.weight: Font.ExtraBold
                            color: "#ffffff"
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 2
                        spacing: 1

                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: step.modelData.title
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            color: C.Theme.text
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            wrapMode: Text.WordWrap
                            text: step.modelData.text
                            font.pixelSize: 13
                            color: C.Theme.textSoft
                        }
                    }
                }
            }

            Repeater {
                model: box.problem ? [] : (box.card.checks || [])

                RowLayout {
                    id: check
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 10

                    Rectangle {
                        implicitWidth: 22
                        implicitHeight: 22
                        radius: 11
                        color: check.modelData.done ? C.Theme.goodButton : "transparent"
                        border.width: check.modelData.done ? 0 : 2
                        border.color: Qt.rgba(1, 1, 1, 0.28)

                        C.Icon {
                            anchors.centerIn: parent
                            visible: check.modelData.done
                            iconName: "check"
                            size: 12
                            color: "#ffffff"
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: check.modelData.text
                        color: check.modelData.done ? C.Theme.text : C.Theme.textSoft
                        font.pixelSize: 15
                        font.weight: Font.Bold
                    }
                }
            }
        }
    }
}

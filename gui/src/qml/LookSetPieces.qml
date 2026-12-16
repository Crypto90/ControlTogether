import QtQuick
import QtQuick.Controls as QQC

import "controls" as C

// What a look's set brings, under its stage (LookSetStage.qml): each piece lit where the look has it,
// "coming" where its set is still being made; Emotes and Entrance play theirs on the stage.
Flow {
    id: pieces

    /** The stage whose look this is. */
    property Item stage: null
    /** The look's scenes, alerts and music: what every look is (false only for the app's own). */
    readonly property bool hasLook: !!stage && stage.lookId.length > 0

    spacing: 8
    visible: hasLook

    Text {
        height: 28
        verticalAlignment: Text.AlignVCenter
        textFormat: Text.PlainText
        font.pixelSize: 11
        font.weight: Font.ExtraBold
        font.letterSpacing: 1
        color: C.Theme.textDim
        text: qsTr("IN THIS LOOK'S SET")
    }

    Repeater {
        model: !pieces.stage ? [] : [
            { label: qsTr("Scenes, alerts and music"), has: true, play: "" },
            { label: pieces.stage.hasSkin ? qsTr("Controller skin: %1").arg(pieces.stage.skin.name) : qsTr("Controller skin"),
              has: pieces.stage.hasSkin, play: "" },
            { label: qsTr("Nameplate"), has: pieces.stage.plateId.length > 0, play: "" },
            { label: pieces.stage.emotePack ? (pieces.stage.emotePack.emotes.length === 1 ? qsTr("1 emote")
                                   : qsTr("%1 emotes").arg(pieces.stage.emotePack.emotes.length)) : qsTr("Emotes"),
              has: !!pieces.stage.listedPack, play: "emote" },
            { label: pieces.stage.entrance ? qsTr("Entrance: %1").arg(pieces.stage.entrance.name) : qsTr("Entrance"),
              has: !!pieces.stage.entrance, play: "entrance" }
        ]

        QQC.AbstractButton {
            id: piece
            required property var modelData
            readonly property color accent: pieces.stage.accent
            height: 28
            width: pieceText.implicitWidth + 22
            enabled: piece.modelData.has && piece.modelData.play.length > 0
            hoverEnabled: true
            focusPolicy: enabled ? Qt.StrongFocus : Qt.NoFocus
            Accessible.role: enabled ? Accessible.Button : Accessible.StaticText
            Accessible.name: piece.modelData.label + (piece.modelData.has ? "" : ". " + qsTr("Coming with the look's set"))
            onClicked: piece.modelData.play === "entrance" ? pieces.stage.playEntrance() : pieces.stage.playEmote()

            background: Rectangle {
                radius: 14
                color: piece.modelData.has ? Qt.rgba(piece.accent.r, piece.accent.g, piece.accent.b, piece.hovered && piece.enabled ? 0.2 : 0.1)
                                           : "transparent"
                border.width: piece.visualFocus ? 2 : 1
                border.color: piece.visualFocus ? C.Theme.focus
                            : piece.modelData.has ? Qt.rgba(piece.accent.r, piece.accent.g, piece.accent.b, 0.5) : C.Theme.lineStrong
            }

            contentItem: Item {
                Text {
                    id: pieceText
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    font.pixelSize: 12
                    font.weight: Font.Bold
                    color: piece.modelData.has ? Qt.tint(piece.accent, Qt.rgba(1, 1, 1, 0.45)) : C.Theme.textDim
                    text: (piece.modelData.has ? (piece.modelData.play ? "▶ " : "✓ ") : "") + piece.modelData.label
                          + (piece.modelData.has ? "" : " · " + qsTr("coming"))
                }
            }
        }
    }
}

import QtQuick
import QtQuick.Controls as QQC

// An answer in a ModalDialog: the controller's button that gives it, then what it does
// ("Delete", "Skip this version"). Out of the focus chain: the dialog moves the focus
// ring between its answers with the arrow keys, so the keys never land in a text.
QQC.AbstractButton {
    id: control
    /** "primary" (the gradient), "danger" (red: what can't be undone), "secondary" or "text". */
    property string kind: "secondary"
    /** The controller button's picture, from root.controllerButton("cross"); empty: none. */
    property url glyph
    /** The dialog's focus ring is on it: Return or Cross gives this answer. */
    property bool ringed: false

    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    implicitHeight: kind === "text" ? 40 : 44
    implicitWidth: row.implicitWidth + (kind === "text" ? 16 : (hasGlyph ? 28 : 36))
    font.pixelSize: kind === "text" ? 14 : 15
    font.weight: Font.ExtraBold

    readonly property bool hasGlyph: glyph.toString().length > 0
    readonly property bool filled: kind === "primary" || kind === "danger"

    Accessible.role: Accessible.Button
    Accessible.name: text

    background: Item {
        // The focus ring, a little outside the button
        Rectangle {
            anchors.fill: parent
            anchors.margins: -5
            radius: height / 2
            color: "transparent"
            border.width: 2
            border.color: Theme.focus
            visible: control.ringed
        }

        Rectangle {
            anchors.fill: parent
            visible: control.kind !== "text"
            radius: height / 2
            border.width: control.filled ? 0 : 1
            border.color: Qt.rgba(1, 1, 1, 0.13)
            color: control.filled ? "transparent" : Qt.rgba(1, 1, 1, 0.06)
            gradient: control.kind === "primary" ? primaryGradient : control.kind === "danger" ? dangerGradient : null

            Gradient {
                id: primaryGradient
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Theme.buttonFrom }
                GradientStop { position: 1; color: Theme.buttonTo }
            }

            Gradient {
                id: dangerGradient
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Theme.bad }
                GradientStop { position: 1; color: "#c92d5b" }
            }

            // A thin light along the top edge of a filled button
            Rectangle {
                visible: control.filled
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: parent.radius
                anchors.rightMargin: parent.radius
                height: 1
                color: Qt.rgba(1, 1, 1, 0.18)
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: "#ffffff"
            opacity: control.down ? 0.14 : control.hovered ? 0.07 : 0
        }
    }

    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight

        Row {
            id: row
            anchors.centerIn: parent
            spacing: 9

            Image {
                visible: control.hasGlyph
                anchors.verticalCenter: parent.verticalCenter
                width: control.kind === "text" ? 22 : 26
                height: width
                sourceSize: Qt.size(width * 2, height * 2)
                source: control.glyph
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: control.text
                font: control.font
                textFormat: Text.PlainText
                color: control.kind === "text" ? Theme.textSoft : Theme.text
            }
        }
    }
}

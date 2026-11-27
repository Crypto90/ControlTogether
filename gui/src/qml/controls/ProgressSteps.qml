import QtQuick
import QtQuick.Shapes

// Where a long task is: what is done (a check), what happens now (turning), what comes next
// (dashed), and where it stopped (red, the reason under it).
Column {
    id: list
    /** [{ text, state: "done" | "now" | "todo" | "failed", note }]: the note is small, beside a
        step at work ("a moment") or under one that failed (the reason). */
    property var items: []
    width: parent ? parent.width : 400
    spacing: 0

    Repeater {
        model: list.items

        Item {
            id: row
            required property var modelData
            readonly property string step: modelData.state || "todo"
            readonly property bool failed: step === "failed"
            width: list.width
            height: Math.max(36, label.implicitHeight + (failed && note.text.length > 0 ? note.implicitHeight + 3 : 0) + 14)

            Item {
                id: dot
                y: 7
                width: 22
                height: 22

                Rectangle {
                    anchors.fill: parent
                    visible: row.step === "done" || row.failed
                    radius: 11
                    color: row.failed ? Qt.rgba(240 / 255, 70 / 255, 110 / 255, 0.17) : Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.16)

                    Icon {
                        anchors.centerIn: parent
                        size: row.failed ? 12 : 12
                        iconName: row.failed ? "close" : "check"
                        color: row.failed ? "#ff7a98" : Theme.good
                    }
                }

                Spinner {
                    visible: row.step === "now"
                    running: visible
                }

                Shape {
                    anchors.fill: parent
                    visible: row.step === "todo"
                    preferredRendererType: Shape.CurveRenderer

                    ShapePath {
                        strokeWidth: 2
                        strokeColor: Qt.rgba(1, 1, 1, 0.18)
                        fillColor: "transparent"
                        strokeStyle: ShapePath.DashLine
                        dashPattern: [1.6, 1.6]
                        PathAngleArc {
                            centerX: 11
                            centerY: 11
                            radiusX: 10
                            radiusY: 10
                            startAngle: 0
                            sweepAngle: 360
                        }
                    }
                }
            }

            Text {
                id: label
                x: 32
                y: 9
                width: parent.width - 32 - (side.visible ? side.implicitWidth + 10 : 0)
                text: row.modelData.text || ""
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: 14
                font.weight: row.step === "now" ? Font.Bold : Font.Normal
                color: row.step === "todo" ? Theme.textDim : row.failed ? "#ff8fa8" : Theme.text
            }

            // Beside a step at work: how long, roughly
            Text {
                id: side
                visible: !row.failed && text.length > 0
                anchors.right: parent.right
                y: 10
                text: row.modelData.note || ""
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: Theme.textDim
            }

            // Under a step that failed: why
            Text {
                id: note
                visible: row.failed && text.length > 0
                x: 32
                anchors.top: label.bottom
                anchors.topMargin: 3
                width: parent.width - 32
                text: row.failed ? (row.modelData.note || "") : ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                font.family: Theme.mono
                font.pixelSize: 12
                lineHeight: 1.25
                color: Theme.textSoft
            }
        }
    }
}

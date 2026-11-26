import QtQuick
import QtQuick.Controls as QQC

// What a long task is doing: one line for now ("Registering…"), a bar while it works, and the
// whole log behind "Show details", so the raw lines are there for whoever wants them.
Column {
    id: box
    /** What happens now, in words. */
    property string status: ""
    /** Still at work: the bar moves. */
    property bool working: true
    /** The log, as the task writes it. */
    property string log: ""
    property bool expanded: false
    width: parent ? parent.width : 460
    spacing: 10

    Row {
        width: parent.width
        spacing: 10
        visible: box.status.length > 0

        Spinner {
            visible: box.working
            running: box.working && box.visible
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            width: parent.width - (box.working ? 32 : 0)
            anchors.verticalCenter: parent.verticalCenter
            text: box.status
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            font.pixelSize: 14
            color: Theme.text
        }
    }

    Rectangle {
        visible: box.working
        width: parent.width
        height: 6
        radius: 3
        color: Qt.rgba(1, 1, 1, 0.07)
        clip: true

        Rectangle {
            id: runner
            width: parent.width * 0.35
            height: parent.height
            radius: 3
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Theme.brandFrom }
                GradientStop { position: 1; color: Theme.brandTo }
            }
            SequentialAnimation on x {
                running: box.working && box.visible
                loops: Animation.Infinite
                NumberAnimation { from: -runner.width; to: runner.parent.width; duration: 1400; easing.type: Easing.InOutQuad }
            }
        }
    }

    QQC.AbstractButton {
        id: more
        visible: box.log.length > 0
        hoverEnabled: true
        focusPolicy: Qt.NoFocus
        height: 24
        width: moreText.implicitWidth + 4
        onClicked: box.expanded = !box.expanded
        contentItem: Text {
            id: moreText
            text: box.expanded ? qsTr("Hide details") : qsTr("Show details")
            font.pixelSize: 13
            font.weight: Font.Bold
            font.underline: more.hovered
            color: Theme.headingSoft
        }
        background: Item {}
    }

    Rectangle {
        visible: box.expanded && box.log.length > 0
        width: parent.width
        height: Math.min(220, logText.implicitHeight + 20)
        radius: 12
        color: "#0d0a20"
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.08)
        clip: true

        Flickable {
            id: logFlick
            anchors.fill: parent
            anchors.margins: 10
            contentHeight: logText.implicitHeight
            contentY: Math.max(0, contentHeight - height)
            boundsBehavior: Flickable.StopAtBounds

            Text {
                id: logText
                width: logFlick.width
                text: box.log
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                font.family: Theme.mono
                font.pixelSize: 12
                lineHeight: 1.3
                color: Theme.textSoft
            }
        }
    }
}

import QtQuick
import QtQuick.Shapes

// A small turning ring in the brand's two colours: something is at work right now.
Item {
    id: spinner
    property int size: 22
    property real lineWidth: 2.5
    property bool running: visible
    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: spinner.lineWidth
        border.color: Qt.rgba(1, 1, 1, 0.12)
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: spinner.lineWidth
            strokeColor: Theme.brandFrom
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: spinner.width / 2
                centerY: spinner.height / 2
                radiusX: (spinner.width - spinner.lineWidth) / 2
                radiusY: radiusX
                startAngle: -135
                sweepAngle: 90
            }
        }

        ShapePath {
            strokeWidth: spinner.lineWidth
            strokeColor: Theme.brandTo
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: spinner.width / 2
                centerY: spinner.height / 2
                radiusX: (spinner.width - spinner.lineWidth) / 2
                radiusY: radiusX
                startAngle: -45
                sweepAngle: 80
            }
        }

        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 900
            loops: Animation.Infinite
            running: spinner.running
        }
    }
}

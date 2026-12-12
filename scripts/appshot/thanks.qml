import QtQuick
import org.streetpea.chiaking
import "../../gui/src/qml" as App

// The card after a good session (gui/src/qml/SupportNotice.qml) over the start page, with the
// stand-in evening's friends, as try.sh renders a page:
//   FILMSHOT_SETTLE=1500 QML_IMPORT_PATH=$PWD/scripts/appshot/qml:$PWD/gui/src/qml QT_QUICK_CONTROLS_STYLE=ControlTogetherStyle \
//     QT_QUICK_CONTROLS_CONF=$PWD/gui/src/qml/qtquickcontrols2.conf build/appshot/appshot scripts/appshot/thanks.qml 1280 800 shot out.png 0
Item {
    id: stage
    property real t: 0
    property string page: "start"
    App.Main {
        id: main
        anchors.fill: parent

        App.SupportNotice {
            id: notice
            // The renderer has no window overlay of its size: the page itself
            parent: main
            minutes: 102
            // The stand-in evening's friends, as the session's list had them before it ended
            people: ["Nova", "Leo", "Mia"].map((n) => ({ name: n, avatarUrl: Qt.resolvedUrl("data/people/" + n.toLowerCase() + ".jpg") }))
        }
    }
    Component.onCompleted: Qt.callLater(() => notice.open())
}

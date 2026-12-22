import QtQuick
import org.streetpea.chiaking

// One settings page in all its length, without the window around it: page=<file in gui/src/qml/settings>, and
// open=<place id> for the live streaming page's places, tiktok=new or tiktok=old for what TikTok still needs.
Rectangle {
    id: stage
    property real t: 0
    property string page: "StreamingPage"
    property string open: ""
    color: "#0c0a1d"
    onOpenChanged: if (loader.item) loader.item.openPlace = open
    Loader {
        x: 24
        y: 24
        width: parent.width - 48
        source: "../../gui/src/qml/settings/" + stage.page + ".qml"
        id: loader
    }
}

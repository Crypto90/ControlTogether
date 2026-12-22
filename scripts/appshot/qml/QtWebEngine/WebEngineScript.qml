import QtQuick

// See WebEngineView.qml here
QtObject {
    enum InjectionPoint { Deferred, DocumentReady, DocumentCreation }
    enum World { MainWorld, ApplicationWorld, UserWorld }
}

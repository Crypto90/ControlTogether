import QtQuick

// The frame of the questions and notes before ModalDialog: kept for a box not moved over yet,
// so that it too gets the measured height, the scrolling body and the ×. Its own answers come
// in its content (in the body); new boxes use ModalDialog with primaryText and the rest.
ModalDialog {
    kind: "info"
    bodyBesideBadge: false
}

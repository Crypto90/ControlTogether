import QtQuick

// A long grid of cards in a scrolling page (the shop's shelf, Controller skins, Your style; the page's
// web/js/inview.js): it takes the whole grid's height in the page, and a GridView in it holds only the rows on the
// screen of the page's Flickable, the next screen made ahead in the background, top to bottom. A card asks
// `seen(item)` (the GridView's delegate: its own y) whether it is on the screen, to move only then.
Item {
    id: grid

    /** The cards (an array: the delegate gets modelData and index). */
    property var model: []
    property Component delegate
    property real cardWidth: 200
    property real cardHeight: 180
    property real spacing: 12
    /** Cards scrolled away are reused for those coming (they must take a new modelData as theirs). */
    property bool reuse: true
    /** The page's scrolling area: the first Flickable up the parents that scrolls up and down, unless given. */
    property Flickable flick: null

    readonly property int count: model ? model.length : 0
    readonly property int columns: Math.max(1, Math.floor((width + spacing) / (cardWidth + spacing)))
    implicitHeight: count > 0 ? Math.ceil(count / columns) * (cardHeight + spacing) - spacing : 0

    /** Where the page shows this grid now, in its own coordinates: from shownFrom to shownTo. */
    readonly property real shownFrom: {
        const f = grid.flick;
        if (!f)
            return 0;
        // again as the page scrolls or its content changes
        f.contentY;
        f.contentHeight;
        grid.y;
        grid.height;
        return f.contentY - grid.mapToItem(f.contentItem, 0, 0).y;
    }
    readonly property real shownTo: shownFrom + (flick ? flick.height : height)

    /** Whether a card (the grid's delegate) is on the screen now. */
    function seen(item) {
        return !!item && grid.visible && item.y + item.height > grid.shownFrom && item.y < grid.shownTo;
    }

    Component.onCompleted: {
        if (grid.flick)
            return;
        for (let p = grid.parent; p; p = p.parent) {
            if (p.contentItem !== undefined && p.contentY !== undefined && p.flickableDirection !== undefined
                && p.flickableDirection !== Flickable.HorizontalFlick && !(p.orientation === ListView.Horizontal)) {
                grid.flick = p;
                return;
            }
        }
    }

    GridView {
        id: view
        interactive: false
        width: grid.width + grid.spacing
        // the screen's part of the grid (all of it while the page shows it whole)
        height: Math.max(0, Math.min(grid.height, grid.flick ? grid.flick.height : grid.height))
        y: Math.max(0, Math.min(grid.height - height, grid.shownFrom))
        contentY: y
        cellWidth: grid.cardWidth + grid.spacing
        cellHeight: grid.cardHeight + grid.spacing
        // the next screen made ahead, in the background (incubated)
        cacheBuffer: Math.max(0, Math.round(height))
        // a card scrolled away becomes the next one (its parts of the same kind stay), not made anew
        reuseItems: grid.reuse
        boundsBehavior: Flickable.StopAtBounds
        model: grid.model
        delegate: grid.delegate
    }
}

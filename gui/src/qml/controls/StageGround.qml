import QtQuick

// The ground of a stage in the settings (Controller skins' controller, Stream scenes' screen): a soft
// light in the middle, a faint grid, round corners and a shadow on the floor where the thing stands.
Canvas {
    id: ground
    /** Where the shadow lies, as a share of the height, and how wide it spreads, as a share of the width. */
    property real floorAt: 0.83
    property real floorSpread: 0.35
    onFloorAtChanged: requestPaint()
    onFloorSpreadChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        const ctx = getContext("2d");
        const w = width, h = height, r = 20;
        ctx.reset();
        ctx.beginPath();
        ctx.roundedRect(0.5, 0.5, w - 1, h - 1, r, r);
        const light = ctx.createRadialGradient(w * 0.5, h * 0.45, 0, w * 0.5, h * 0.45, Math.max(w, h) * 0.7);
        light.addColorStop(0, "#1b2030");
        light.addColorStop(0.7, "#10131a");
        light.addColorStop(1, "#0c0e13");
        ctx.fillStyle = light;
        ctx.fill();
        ctx.save();
        ctx.clip();
        ctx.strokeStyle = "rgba(255,255,255,0.025)";
        ctx.lineWidth = 1;
        for (let x = 28; x < w; x += 28) {
            ctx.beginPath();
            ctx.moveTo(x + 0.5, 0);
            ctx.lineTo(x + 0.5, h);
            ctx.stroke();
        }
        for (let y = 28; y < h; y += 28) {
            ctx.beginPath();
            ctx.moveTo(0, y + 0.5);
            ctx.lineTo(w, y + 0.5);
            ctx.stroke();
        }
        // The floor under the controller
        const rx = w * ground.floorSpread, ry = h * 0.11;
        ctx.translate(w * 0.5, h * ground.floorAt);
        ctx.scale(1, ry / rx);
        const floor = ctx.createRadialGradient(0, 0, 0, 0, 0, rx);
        floor.addColorStop(0, "rgba(0,0,0,0.55)");
        floor.addColorStop(1, "rgba(0,0,0,0)");
        ctx.fillStyle = floor;
        ctx.beginPath();
        ctx.arc(0, 0, rx, 0, Math.PI * 2);
        ctx.fill();
        ctx.restore();
        ctx.beginPath();
        ctx.roundedRect(0.5, 0.5, w - 1, h - 1, r, r);
        ctx.strokeStyle = "#262c3a";
        ctx.stroke();
    }
}

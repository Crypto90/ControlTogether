// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The PS4 and the Xbox controller in the free colours (docs/controller-skins.md), as the PS5 one is
// drawn by hud.js's PadView: CryptoPad's pictures (web/pad/<folder>/, the app's
// gui/res/overlay/cryptopad/static/images/), laid out as CryptoPad's own pages lay them out
// (its static/ps4-controller.css and custom.css, background positions that wrap worked out). The
// table between the markers is the app's gui/src/qml/controls/padshapes.js word for word (but for
// "export const" there and "var" here); test/web/padshapes.test.mjs holds them together.
//
// A part of a controller: its picture's file, where it stands (x, y, w, h) in the drawing's own
// pixels, which piece of the picture shows (cx, cy; px, py while pressed), and how it moves:
//   "show"  only while its control is pressed;
//   "press" always, the pressed piece (and dy lower) while pressed;
//   "fade"  as far as its trigger is pulled;
//   "stick" always, moved with its stick, the pressed piece while the stick is pushed in.
// "flip" mirrors it, "fit" draws the whole picture fitted into its place (no piece).

// <pad-shapes>
export const PAD_SHAPES = {
  "ds4": {
    "w": 806, "h": 599, "plain": "PS4",
    "folders": ["PS4", "PS4 (blue)", "PS4 (dracula)", "PS4 (red)", "PS4 (white)"],
    "parts": [
      { "file": "triggers.svg", "x": 109, "y": 0, "w": 99, "h": 90, "cx": 0, "cy": 0, "how": "fade", "on": "l2" },
      { "file": "triggers.svg", "x": 598, "y": 0, "w": 99, "h": 90, "cx": 100.9, "cy": 0, "how": "fade", "on": "r2" },
      { "file": "bumper.svg", "x": 109, "y": 94, "w": 99, "h": 22, "cx": 0, "cy": 0, "how": "show", "on": "l1" },
      { "file": "bumper.svg", "x": 598, "y": 94, "w": 99, "h": 22, "cx": 0, "cy": 0, "how": "show", "on": "r1", "flip": true },
      { "file": "start.svg", "x": 227, "y": 142, "w": 28, "h": 46, "cx": 0, "cy": 0, "how": "show", "on": "share" },
      { "file": "start.svg", "x": 551, "y": 142, "w": 28, "h": 46, "cx": 0, "cy": 0, "how": "show", "on": "options" },
      { "file": "touchpad.svg", "x": 272, "y": 122, "w": 262, "h": 151, "how": "show", "on": "touchpad", "fit": true },
      { "file": "meta.svg", "x": 382, "y": 341, "w": 42, "h": 42, "how": "show", "on": "home", "fit": true },
      { "file": "buttons.svg", "x": 623, "y": 267, "w": 56, "h": 55, "cx": 0, "cy": 0, "px": 0, "py": 56, "how": "press", "on": "cross" },
      { "file": "buttons.svg", "x": 681, "y": 215, "w": 56, "h": 55, "cx": 56, "cy": 0, "px": 56, "py": 56, "how": "press", "on": "circle" },
      { "file": "buttons.svg", "x": 571, "y": 215, "w": 56, "h": 55, "cx": 112, "cy": 0, "px": 112, "py": 56, "how": "press", "on": "square" },
      { "file": "buttons.svg", "x": 623, "y": 166, "w": 56, "h": 55, "cx": 168, "cy": 0, "px": 168, "py": 56, "how": "press", "on": "triangle" },
      { "file": "face.svg", "x": 136, "y": 181, "w": 36, "h": 52, "cx": 37, "cy": 0, "px": 37, "py": 52, "how": "press", "on": "up" },
      { "file": "face.svg", "x": 136, "y": 255, "w": 36, "h": 52, "cx": 0, "cy": 0, "px": 0, "py": 52, "how": "press", "on": "down" },
      { "file": "face.svg", "x": 92, "y": 225, "w": 52, "h": 36, "cx": 74.5, "cy": 0, "px": 74.5, "py": 52, "how": "press", "on": "left" },
      { "file": "face.svg", "x": 165, "y": 225, "w": 52, "h": 36, "cx": 126.5, "cy": 0, "px": 126.5, "py": 52, "how": "press", "on": "right" },
      { "file": "sticks.svg", "x": 228, "y": 308, "w": 94, "h": 94, "cx": 0, "cy": 0, "px": 96, "py": 0, "how": "stick", "on": "l" },
      { "file": "sticks.svg", "x": 484, "y": 308, "w": 94, "h": 94, "cx": 0, "cy": 0, "px": 96, "py": 0, "how": "stick", "on": "r" }
    ]
  },
  "xb": {
    "w": 750, "h": 630, "plain": "Xbox",
    "folders": ["Xbox", "Xbox (blue)", "Xbox (dracula)", "Xbox (white)"],
    "parts": [
      { "file": "trigger.svg", "x": 152, "y": 0, "w": 88, "h": 121, "cx": 0, "cy": 0, "how": "fade", "on": "l2" },
      { "file": "trigger.svg", "x": 510, "y": 0, "w": 88, "h": 121, "cx": 0, "cy": 0, "how": "fade", "on": "r2", "flip": true },
      { "file": "bumper.svg", "x": 107, "y": 129, "w": 170, "h": 61, "cx": 0, "cy": 0, "how": "show", "on": "l1" },
      { "file": "bumper.svg", "x": 473, "y": 129, "w": 170, "h": 61, "cx": 0, "cy": 0, "how": "show", "on": "r1", "flip": true },
      { "file": "start-select.svg", "x": 306, "y": 264, "w": 33, "h": 33, "cx": 0, "cy": 0, "how": "show", "on": "share" },
      { "file": "start-select.svg", "x": 414, "y": 264, "w": 33, "h": 33, "cx": 34.409, "cy": 0, "how": "show", "on": "options" },
      { "file": "abxy.svg", "x": 543, "y": 300, "w": 48, "h": 48, "cx": 0, "cy": 0, "px": 0, "py": 48, "dy": 5, "how": "press", "on": "cross" },
      { "file": "abxy.svg", "x": 593, "y": 250, "w": 48, "h": 48, "cx": 49, "cy": 0, "px": 49, "py": 48, "dy": 5, "how": "press", "on": "circle" },
      { "file": "abxy.svg", "x": 492, "y": 250, "w": 48, "h": 48, "cx": 98, "cy": 0, "px": 98, "py": 48, "dy": 5, "how": "press", "on": "square" },
      { "file": "abxy.svg", "x": 543, "y": 199, "w": 48, "h": 48, "cx": 147.574, "cy": 0, "px": 147.574, "py": 48, "dy": 5, "how": "press", "on": "triangle" },
      { "file": "dpad.svg", "x": 261, "y": 345, "w": 34, "h": 56, "cx": 36.659, "cy": 0, "how": "show", "on": "up" },
      { "file": "dpad.svg", "x": 261, "y": 400, "w": 34, "h": 56, "cx": 0, "cy": 0, "how": "show", "on": "down" },
      { "file": "dpad.svg", "x": 223, "y": 383, "w": 55, "h": 35, "cx": 0, "cy": 93, "how": "show", "on": "left" },
      { "file": "dpad.svg", "x": 278, "y": 383, "w": 55, "h": 35, "cx": 0, "cy": 57, "how": "show", "on": "right" },
      { "file": "stick.svg", "x": 144, "y": 239, "w": 83, "h": 83, "cx": 85, "cy": 0, "px": 0, "py": 0, "how": "stick", "on": "l" },
      { "file": "stick.svg", "x": 432, "y": 352, "w": 83, "h": 83, "cx": 85, "cy": 0, "px": 0, "py": 0, "how": "stick", "on": "r" }
    ]
  }
};

export const PAD_COLOURS = {
  "PS5": { "ds4": "PS4 (white)", "xb": "Xbox (white)" },
  "PS5 (30th anniversary)": { "ds4": "PS4 (white)", "xb": "Xbox (white)" },
  "PS5 (black)": { "ds4": "PS4", "xb": "Xbox" },
  "PS5 (chroma indigo)": { "ds4": "PS4 (blue)", "xb": "Xbox (dracula)" },
  "PS5 (chroma pearl)": { "ds4": "PS4 (white)", "xb": "Xbox (white)" },
  "PS5 (chroma teal)": { "ds4": "PS4 (blue)", "xb": "Xbox (blue)" },
  "PS5 (cobalt blue)": { "ds4": "PS4 (blue)", "xb": "Xbox (blue)" },
  "PS5 (cosmic red)": { "ds4": "PS4 (red)", "xb": "Xbox" },
  "PS5 (galactic purple)": { "ds4": "PS4 (dracula)", "xb": "Xbox (dracula)" },
  "PS5 (gray camouflage)": { "ds4": "PS4", "xb": "Xbox" },
  "PS5 (nova pink)": { "ds4": "PS4 (dracula)", "xb": "Xbox (dracula)" },
  "PS5 (starlight blue)": { "ds4": "PS4 (blue)", "xb": "Xbox (blue)" },
  "PS5 (sterling silver)": { "ds4": "PS4 (white)", "xb": "Xbox (white)" },
  "PS5 (volcanic red)": { "ds4": "PS4 (red)", "xb": "Xbox" }
};
// </pad-shapes>

/** The bits of a controller state's buttons, as everywhere in the app (PadView's, SkinPad's). */
export const PAD_BITS = {
  cross: 1 << 0, circle: 1 << 1, square: 1 << 2, triangle: 1 << 3,
  left: 1 << 4, right: 1 << 5, up: 1 << 6, down: 1 << 7,
  l1: 1 << 8, r1: 1 << 9, l3: 1 << 10, r3: 1 << 11,
  options: 1 << 12, share: 1 << 13, touchpad: 1 << 14, home: 1 << 15,
};

/** The shape a controller kind is drawn as (coplay's ControllerKind: 1 DualSense, 2 Xbox, 3 another, 4 DualShock 4). */
export function shapeOfKind(kind) {
  return kind === 4 ? 'ds4' : kind === 2 ? 'xb' : 'ds';
}

/**
 * The kind a player shows the others: what they hold, or the shape they chose for it (Controller
 * shape: "" Automatic, "ds", "ds4", "xb"). No controller stays no controller.
 */
export function shownKind(held, shape) {
  if (!held) return 0;
  return shape === 'ds' ? 1 : shape === 'ds4' ? 4 : shape === 'xb' ? 2 : held;
}

/**
 * The pictures' folder a free colour is drawn from on a shape: on the PS5 controller the colour
 * itself, on the others the nearest of theirs; no colour (or one this does not know): the plain
 * controller of the shape (the white PS5, the black PS4 and Xbox).
 */
export function padFolder(shape, colour) {
  if (shape === 'ds4' || shape === 'xb') {
    const near = Object.prototype.hasOwnProperty.call(PAD_COLOURS, colour) ? PAD_COLOURS[colour][shape] : '';
    return near || PAD_SHAPES[shape].plain;
  }
  return Object.prototype.hasOwnProperty.call(PAD_COLOURS, colour) ? colour : 'PS5';
}

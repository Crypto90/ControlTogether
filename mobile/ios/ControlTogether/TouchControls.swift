// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A controller drawn over the game: a stick that appears where the left thumb lands, the d-pad, the
// face buttons, shoulders and triggers, the right stick, Options, Create and the PS button. Each
// control follows its own finger, so several work at once; each press is felt.

import CTCore
import SwiftUI
import UIKit

struct TouchControls: View {
    @EnvironmentObject var model: AppModel
    let playstation: Bool
    let onPad: (PadState) -> Void

    @State private var pressed: Set<String> = []
    @State private var left: CGPoint?
    @State private var leftOrigin: CGPoint?
    @State private var right: CGPoint?
    private let feel = UIImpactFeedbackGenerator(style: .light)

    var body: some View {
        GeometryReader { geo in
            let w = geo.size.width
            let h = geo.size.height
            let u = min(1, min(w, h) / 380)
            ZStack {
                // The left stick: anywhere low on the left
                Color.clear
                    .contentShape(Rectangle())
                    .frame(width: w * 0.42, height: h * 0.5)
                    .position(x: w * 0.21, y: h * 0.75)
                    .gesture(DragGesture(minimumDistance: 0)
                        .onChanged { g in
                            if leftOrigin == nil { leftOrigin = g.startLocation }
                            left = CGPoint(x: g.location.x - g.startLocation.x, y: g.location.y - g.startLocation.y)
                            send()
                        }
                        .onEnded { _ in left = nil; leftOrigin = nil; send() })
                stick(origin: leftOrigin.map { CGPoint(x: $0.x, y: $0.y + h * 0.5) } ?? CGPoint(x: 150 * u, y: h - 96 * u),
                      push: left, radius: 54 * u, active: left != nil)
                    .allowsHitTesting(false)

                // The right stick
                stick(origin: CGPoint(x: w - 230 * u, y: h - 74 * u), push: right, radius: 44 * u, active: right != nil)
                    .gesture(DragGesture(minimumDistance: 0)
                        .onChanged { g in right = CGPoint(x: g.translation.width, y: g.translation.height); send() }
                        .onEnded { _ in right = nil; send() })

                let fx = w - 92 * u, fy = h - 150 * u, gap = 44 * u
                let names = playstation ? ["✕", "○", "□", "△"] : ["A", "B", "X", "Y"]
                button("cross", names[0], CGPoint(x: fx, y: fy + gap), 30 * u)
                button("circle", names[1], CGPoint(x: fx + gap, y: fy), 30 * u)
                button("square", names[2], CGPoint(x: fx - gap, y: fy), 30 * u)
                button("triangle", names[3], CGPoint(x: fx, y: fy - gap), 30 * u)

                let dx = 96 * u, dy = h * 0.42
                button("up", "▲", CGPoint(x: dx, y: dy - 40 * u), 24 * u)
                button("down", "▼", CGPoint(x: dx, y: dy + 40 * u), 24 * u)
                button("left", "◀", CGPoint(x: dx - 40 * u, y: dy), 24 * u)
                button("right", "▶", CGPoint(x: dx + 40 * u, y: dy), 24 * u)

                button("l1", playstation ? "L1" : "LB", CGPoint(x: 70 * u, y: 82 * u), 26 * u, wide: true)
                button("l2", playstation ? "L2" : "LT", CGPoint(x: 70 * u, y: 30 * u), 22 * u, wide: true)
                button("r1", playstation ? "R1" : "RB", CGPoint(x: w - 70 * u, y: 82 * u), 26 * u, wide: true)
                button("r2", playstation ? "R2" : "RT", CGPoint(x: w - 70 * u, y: 30 * u), 22 * u, wide: true)
                button("share", playstation ? "Create" : "View", CGPoint(x: w / 2 - 72 * u, y: 30 * u), 18 * u, wide: true)
                button("ps", playstation ? "PS" : "Home", CGPoint(x: w / 2, y: 30 * u), 18 * u)
                button("options", playstation ? "Options" : "Menu", CGPoint(x: w / 2 + 72 * u, y: 30 * u), 18 * u, wide: true)
            }
            .onAppear { freeArea(geo.size) }
            .onChange(of: geo.size) { freeArea($0) }
        }
        .onDisappear { model.touchInsets = nil }
    }

    /// Where the display on the game picture keeps its corners (AppModel.touchInsets): beside the shoulder buttons
    /// (L1 and L2 reach 114 from the left edge, R1 and R2 from the right); its notes go between the sticks.
    private func freeArea(_ size: CGSize) {
        let u = min(1, min(size.width, size.height) / 380)
        // and the D-pad (from the left edge to 160, from 0.42 of the height less 64 down), which a long list of
        // players at the left goes beside
        model.touchInsets = [124 * u, 0, 124 * u, 0, 168 * u, size.height * 0.42 - 72 * u]
    }

    private func stick(origin: CGPoint, push: CGPoint?, radius: CGFloat, active: Bool) -> some View {
        let p = clamp(push ?? .zero, radius)
        return ZStack {
            Circle().fill(Color.white.opacity(active ? 0.16 : 0.08))
                .overlay(Circle().stroke(Color.white.opacity(0.22), lineWidth: 1.5))
                .frame(width: radius * 2, height: radius * 2)
            Circle().fill(active ? Ct.focus.opacity(0.55) : Color.white.opacity(0.28))
                .frame(width: radius * 0.92, height: radius * 0.92)
                .offset(x: p.x, y: p.y)
        }
        .position(origin)
    }

    private func button(_ id: String, _ label: String, _ at: CGPoint, _ r: CGFloat, wide: Bool = false) -> some View {
        let on = pressed.contains(id)
        let shape = RoundedRectangle(cornerRadius: wide ? r * 0.8 : r)
        return Text(label)
            .font(Ct.font(wide ? 11 : 15, .bold))
            .foregroundColor(.white.opacity(0.92))
            .frame(width: wide ? r * 3.4 : r * 2, height: wide ? r * 1.6 : r * 2)
            .background(shape.fill(on ? Ct.focus.opacity(0.5) : Color.white.opacity(0.12)))
            .overlay(shape.stroke(on ? Ct.focus : Color.white.opacity(0.3), lineWidth: 1.5))
            .contentShape(shape)
            .position(at)
            .gesture(DragGesture(minimumDistance: 0)
                .onChanged { _ in
                    if !pressed.contains(id) {
                        pressed.insert(id)
                        feel.impactOccurred()
                        send()
                    }
                }
                .onEnded { _ in pressed.remove(id); send() })
    }

    private func clamp(_ v: CGPoint, _ r: CGFloat) -> CGPoint {
        let len = (v.x * v.x + v.y * v.y).squareRoot()
        return len > r ? CGPoint(x: v.x * r / len, y: v.y * r / len) : v
    }

    private func send() {
        var b: UInt32 = 0
        let bits: [String: Int32] = [
            "cross": Int32(CT_BUTTON_CROSS), "circle": Int32(CT_BUTTON_CIRCLE), "square": Int32(CT_BUTTON_SQUARE),
            "triangle": Int32(CT_BUTTON_TRIANGLE), "up": Int32(CT_BUTTON_DPAD_UP), "down": Int32(CT_BUTTON_DPAD_DOWN),
            "left": Int32(CT_BUTTON_DPAD_LEFT), "right": Int32(CT_BUTTON_DPAD_RIGHT), "l1": Int32(CT_BUTTON_L1),
            "r1": Int32(CT_BUTTON_R1), "share": Int32(CT_BUTTON_SHARE), "ps": Int32(CT_BUTTON_PS), "options": Int32(CT_BUTTON_OPTIONS),
        ]
        for id in pressed { if let bit = bits[id] { b |= UInt32(bit) } }
        func axis(_ v: CGFloat, _ r: CGFloat) -> Int16 { Int16(max(-32768, min(32767, Int(v / r * 32767)))) }
        let l = clamp(left ?? .zero, 54)
        let rr = clamp(right ?? .zero, 44)
        onPad(PadState(buttons: b, l2: pressed.contains("l2") ? 255 : 0, r2: pressed.contains("r2") ? 255 : 0,
                       lx: axis(l.x, 54), ly: axis(l.y, 54), rx: axis(rr.x, 44), ry: axis(rr.y, 44)))
    }
}

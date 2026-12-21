// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The desktop app's colours (gui/src/qml/controls/Theme.qml), its typeface, and its cards and buttons.

import SwiftUI

enum Ct {
    static let ground = Color(hex: 0x0C0A1D)
    static let card = Color(hex: 0x15122B)
    static let cardHigh = Color(hex: 0x1A1535)
    static let raised = Color(hex: 0x1D1938)
    static let field = Color(hex: 0x0F0C22)
    static let popup = Color(hex: 0x1B1735)
    static let line = Color.white.opacity(0.08)
    static let lineStrong = Color.white.opacity(0.14)
    static let brandFrom = Color(hex: 0x8C52FF)
    static let brandTo = Color(hex: 0xF0469B)
    static let nameFrom = Color(hex: 0xA77BFF)
    static let nameTo = Color(hex: 0x00F2FF)
    static let buttonFrom = Color(hex: 0x7A3CF5)
    static let buttonTo = Color(hex: 0xC92D7B)
    static let heading = Color(hex: 0x7C86FF)
    static let headingSoft = Color(hex: 0xA9B0FF)
    static let focus = Color(hex: 0x00F2FF)
    static let good = Color(hex: 0x34D399)
    static let wait = Color(hex: 0xF5B942)
    static let bad = Color(hex: 0xF0466E)
    static let text = Color(hex: 0xF3F1FF)
    static let textSoft = Color(hex: 0xB9B4D6)
    static let textDim = Color(hex: 0x8F8AAD)

    static var nameGradient: LinearGradient { LinearGradient(colors: [nameFrom, nameTo], startPoint: .leading, endPoint: .trailing) }
    static var buttonGradient: LinearGradient { LinearGradient(colors: [buttonFrom, buttonTo], startPoint: .leading, endPoint: .trailing) }

    static func font(_ size: CGFloat, _ weight: Font.Weight = .regular) -> Font {
        Font.custom("Plus Jakarta Sans", size: size).weight(weight)
    }
}

extension Color {
    init(hex: UInt32) {
        self.init(red: Double((hex >> 16) & 0xff) / 255, green: Double((hex >> 8) & 0xff) / 255, blue: Double(hex & 0xff) / 255)
    }
}

struct CtCard<Content: View>: View {
    @ViewBuilder var content: Content
    var body: some View {
        VStack(alignment: .leading, spacing: 0) { content }
            .padding(18)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 18).fill(Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 18).stroke(Ct.line, lineWidth: 1))
    }
}

/// A button as the app's: the gradient one starts something, the quiet one is the rest.
struct CtButtonStyle: ButtonStyle {
    var primary = true
    /// Its padding, sideways and up and down (smaller ones in the start page's header and cards).
    var h: CGFloat = 20
    var v: CGFloat = 12
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(Ct.font(15, .bold))
            .foregroundColor(.white)
            .padding(.horizontal, h)
            .padding(.vertical, v)
            .background(
                Capsule().fill(primary ? AnyShapeStyle(Ct.buttonGradient) : AnyShapeStyle(Ct.cardHigh))
            )
            .overlay(Capsule().stroke(primary ? Color.clear : Ct.lineStrong, lineWidth: 1))
            .opacity(configuration.isPressed ? 0.8 : 1)
            .scaleEffect(configuration.isPressed ? 0.98 : 1)
    }
}

/// The start page's light buttons, as the desktop's: Host… on its door (white), a card's Play (light).
struct SolidButtonStyle: ButtonStyle {
    var fill: Color = .white
    var h: CGFloat = 26
    var v: CGFloat = 13
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(Ct.font(15, .bold))
            .foregroundColor(Color(hex: 0x1B1340))
            .lineLimit(1)
            .padding(.horizontal, h)
            .padding(.vertical, v)
            .background(Capsule().fill(fill))
            .opacity(configuration.isPressed ? 0.85 : 1)
            .scaleEffect(configuration.isPressed ? 0.98 : 1)
    }
}

/// One of the desktop's line icons (gui/res/ui, UiIcons.swift), fitted into its frame: lines round, as the desktop draws them.
struct CtIcon: View {
    let name: String
    var color: Color = .white

    var body: some View {
        Canvas { ctx, size in
            let k = min(size.width, size.height) / 24
            let t = CGAffineTransform(a: k, b: 0, c: 0, d: k, tx: (size.width - 24 * k) / 2, ty: (size.height - 24 * k) / 2)
            for shape in UiIconData.icons[name] ?? [] {
                let path = shape.path.applying(t)
                if shape.line > 0 {
                    ctx.stroke(path, with: .color(color), style: StrokeStyle(lineWidth: shape.line * k, lineCap: .round, lineJoin: .round))
                } else {
                    ctx.fill(path, with: .color(color))
                }
            }
        }
        .accessibilityHidden(true)
    }
}

/// A button's words with the desktop's icon before them (17 pt) and one after them (16 pt), in the words' colour.
struct IconLabel: View {
    let text: String
    var icon: String?
    var trailing: String?
    var color: Color = .white

    var body: some View {
        HStack(spacing: 9) {
            if let icon = icon {
                CtIcon(name: icon, color: color).frame(width: 17, height: 17)
            }
            Text(text).lineLimit(1)
            if let trailing = trailing {
                CtIcon(name: trailing, color: color).frame(width: 16, height: 16)
            }
        }
    }
}

/// A button that is only an icon, as the desktop's header (Friends, Settings): its words for VoiceOver; `badge`: what is new on it.
struct CtIconButton: View {
    let icon: String
    let label: String
    var size: CGFloat = 46
    var badge = 0
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            CtIcon(name: icon)
                .frame(width: size * 0.46, height: size * 0.46)
                .frame(width: size, height: size)
                .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color.white.opacity(0.05)))
                .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).stroke(Color.white.opacity(0.09), lineWidth: 1))
                .contentShape(RoundedRectangle(cornerRadius: 14, style: .continuous))
        }
        .buttonStyle(.plain)
        .accessibilityLabel(label)
        .overlay(alignment: .topTrailing) {
            if badge > 0 {
                Text(badge > 99 ? "99+" : "\(badge)").font(Ct.font(11, .bold)).foregroundColor(.white)
                    .padding(.horizontal, 6).padding(.vertical, 1)
                    .background(Capsule().fill(Ct.brandTo))
                    .offset(x: 6, y: -6)
                    .allowsHitTesting(false)
            }
        }
    }
}

struct Pill: View {
    let text: String
    var color: Color = Ct.headingSoft
    var body: some View {
        Text(text)
            .font(Ct.font(12, .bold))
            .foregroundColor(color)
            .padding(.horizontal, 10)
            .padding(.vertical, 4)
            .background(Capsule().fill(color.opacity(0.14)))
    }
}

/// Lays its children in rows, as many as fit, then the next row.
struct Flow: Layout {
    var spacing: CGFloat = 6

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let width = proposal.width ?? .infinity
        var x: CGFloat = 0, y: CGFloat = 0, row: CGFloat = 0, widest: CGFloat = 0
        for v in subviews {
            let s = v.sizeThatFits(.unspecified)
            if x > 0 && x + s.width > width { y += row + spacing; x = 0; row = 0 }
            x += s.width + spacing
            row = max(row, s.height)
            widest = max(widest, x - spacing)
        }
        return CGSize(width: min(widest, width), height: y + row)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        var x = bounds.minX, y = bounds.minY, row: CGFloat = 0
        for v in subviews {
            let s = v.sizeThatFits(.unspecified)
            if x > bounds.minX && x + s.width > bounds.maxX { y += row + spacing; x = bounds.minX; row = 0 }
            v.place(at: CGPoint(x: x, y: y), proposal: ProposedViewSize(s))
            x += s.width + spacing
            row = max(row, s.height)
        }
    }
}

// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings › Picture › Rendering and Your screen, the desktop's (gui/src/qml/settings/PicturePage.qml),
// its custom renderer settings (PlaceboSettingsDialog.qml, from the core's pages: ctrender.h) and the
// stream menu's Quality and Smoother motion (StreamMenuContent.qml). The desktop's words. Its Renderer
// (Vulkan or OpenGL) and Vulkan deferred swap are the desktop's own: an iPhone or iPad draws with Metal.

import CTCore
import SwiftUI

private let colourSpaces = ["Auto", "BT.601 NTSC", "BT.601 PAL", "BT.709 (sRGB)", "BT.470 M", "EBU 3213-E", "BT.2020 (wide)",
                            "Apple RGB (wide)", "Adobe RGB (wide)", "ProPhoto RGB (wide)", "CIE 1931 RGB (wide)", "DCI-P3 (wide)",
                            "Display P3 (wide)", "V-Gamut (wide)", "S-Gamut (wide)", "Film C (wide)", "ACES AP0 (wide)", "ACES AP1 (wide)"]
private let brightnessCurves = ["Auto", "BT.1886 (SDR)", "sRGB (SDR)", "Linear (SDR)", "Gamma 1.8 (SDR)", "Gamma 2.0 (SDR)",
                                "Gamma 2.2 (SDR)", "Gamma 2.4 (SDR)", "Gamma 2.6 (SDR)", "Gamma 2.8 (SDR)", "ProPhoto RGB (SDR)",
                                "Digital cinema (SDR)", "PQ (HDR)", "HLG (HDR)", "V-Log (HDR)", "S-Log1 (HDR)", "S-Log2 (HDR)"]
/// What the sliders for a set peak brightness (nits) and contrast (:1) stop at, as the desktop's.
private let peakSteps = [10, 50, 80, 100, 120, 150, 200, 250, 300, 350, 400, 450, 500, 600, 700, 800, 900, 1000, 1100, 1200,
                         1400, 1500, 1600, 1800, 2000, 2500, 3000, 4000, 5000, 10000]
private let contrastSteps = [10, 20, 50, 100, 200, 300, 500, 700, 800, 1000, 1200, 1500, 2000, 2500, 3000, 4000, 5000, 6000,
                             7000, 10000, 20000, 50000, 100000, 1000000]
private let motionNames = ["Off", "Blend pictures", "Generate pictures (preview)"]

private func number(_ v: Int) -> String { NumberFormatter.localizedString(from: NSNumber(value: v), number: .decimal) }

/// Rendering and Your screen, beside the picture's other settings; the custom renderer settings open from here.
struct RenderingSections: View {
    @State private var preset = RenderSettings.preset
    @State private var vsync = RenderSettings.vsync
    @State private var queue = RenderSettings.frameQueue
    @State private var smooth = RenderSettings.smooth
    @State private var mixer = RenderSettings.mixer
    @State private var custom = false

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            MoreSection("Rendering") {
                MoreOption("Quality preset", "Upscaling and filters. Also in the stream menu.") {
                    MorePick(RenderSettings.presetNames[preset], RenderSettings.presetNames) { i in
                        preset = i
                        RenderSettings.preset = i
                    }
                }
                if preset == RenderSettings.custom {
                    MoreOption("Custom renderer settings", "Scaling, debanding, tone mapping and more.") {
                        Button("Open…") { custom = true }.buttonStyle(SmallButton(primary: false))
                    }
                    .padding(.leading, 12)
                }
                MoreOption("Vertical sync", "Avoids tearing; can add a little delay.") {
                    Toggle("", isOn: $vsync).labelsHidden().tint(Ct.buttonFrom).onChange(of: vsync) { RenderSettings.vsync = $0 }
                }
                MoreOption("Frame delivery", queue ? "Pictures wait in a short queue and are shown on time: steadier, a little later."
                           : smooth > 0 ? "Smoother motion is on, so the frame queue is used until you turn it off."
                           : "Each picture is shown as soon as it arrives: the least delay.") {
                    segments(["Direct", "Frame queue"], queue ? 1 : 0) { i in
                        queue = i == 1
                        RenderSettings.frameQueue = queue
                    }
                }
                MoreOption("Smoother motion", smooth == 2
                           ? "Makes pictures in between, so a game at 30 frames a second moves like one at 60. Adds about half a picture of delay: best for slower games and watching. Only on this device."
                           : smooth == 1 ? "Blends neighbouring pictures: softer motion, almost no delay." : "Every picture as it comes.") {
                    segments(motionNames, smooth) { i in
                        smooth = i
                        RenderSettings.smooth = i
                    }
                }
                if smooth == 1 {
                    MoreOption("Blend with") {
                        MorePick(RenderSettings.mixerNames[mixer], RenderSettings.mixerNames) { i in
                            mixer = i
                            RenderSettings.mixer = i
                        }
                    }
                    .padding(.leading, 12)
                }
                if !RenderSettings.available {
                    Text("This build of the app has no renderer: the picture goes to the screen as the system shows it.")
                        .font(Ct.font(12)).foregroundColor(Ct.headingSoft).padding(.top, 8)
                }
            }
            YourScreenSection()
        }
        .onAppear { RenderSettings.seed() }
        .fullScreenCover(isPresented: $custom) { RendererSheet() }
    }

    private func segments(_ names: [String], _ chosen: Int, _ pick: @escaping (Int) -> Void) -> some View {
        Flow(spacing: 6) {
            ForEach(Array(names.enumerated()), id: \.offset) { i, n in
                Button(n) { pick(i) }.buttonStyle(SmallButton(primary: chosen == i))
            }
        }
    }
}

/// Your screen: what this screen is, for the renderer's colours and brightness.
private struct YourScreenSection: View {
    @State private var prim = RenderSettings.colourSpace
    @State private var trc = RenderSettings.brightnessCurve
    @State private var peak = RenderSettings.peak
    @State private var contrast = RenderSettings.contrast

    var body: some View {
        MoreSection("Your screen", text: "Leave all on Auto unless colours or brightness look wrong. These describe this screen, not the console.") {
            ViewThatFits(in: .horizontal) {
                // Two side by side where there is room, as the desktop's grid
                VStack(spacing: 10) {
                    HStack(alignment: .top, spacing: 10) { colourSpace; curve }
                    HStack(alignment: .top, spacing: 10) { peakChoice; contrastChoice }
                }
                .frame(minWidth: 360)
                VStack(spacing: 10) { colourSpace; curve; peakChoice; contrastChoice }
            }
            if peak != 0 {
                StepSlider(title: "Peak brightness value", steps: peakSteps, value: peak, shown: "\(number(peak)) nits") { v in
                    peak = v
                    RenderSettings.peak = v
                }
            }
            if contrast > 0 {
                StepSlider(title: "Contrast value", steps: contrastSteps, value: contrast, shown: "\(number(contrast)):1") { v in
                    contrast = v
                    RenderSettings.contrast = v
                }
            }
        }
    }

    private var colourSpace: some View {
        choice("Colour space") {
            MorePick(colourSpaces[min(max(prim, 0), colourSpaces.count - 1)], colourSpaces) { i in
                prim = i
                RenderSettings.colourSpace = i
            }
        }
    }

    private var curve: some View {
        choice("Brightness curve") {
            MorePick(brightnessCurves[min(max(trc, 0), brightnessCurves.count - 1)], brightnessCurves) { i in
                trc = i
                RenderSettings.brightnessCurve = i
            }
        }
    }

    private var peakChoice: some View {
        choice("Peak brightness") {
            MorePick(peak == 0 ? "Auto" : "Set by hand", ["Auto", "Set by hand"]) { i in
                peak = i == 0 ? 0 : (peak == 0 ? 1000 : peak)
                RenderSettings.peak = peak
            }
        }
    }

    private var contrastChoice: some View {
        choice("Contrast") {
            MorePick(contrast == 0 ? "Auto" : contrast == -1 ? "Infinite (OLED)" : "Set by hand", ["Auto", "Infinite (OLED)", "Set by hand"]) { i in
                contrast = i == 0 ? 0 : i == 1 ? -1 : (contrast <= 0 ? 1000 : contrast)
                RenderSettings.contrast = contrast
            }
        }
    }

    private func choice<Control: View>(_ title: String, @ViewBuilder _ control: () -> Control) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(Ct.font(12, .bold)).foregroundColor(Ct.textSoft)
            control()
        }
        .padding(12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.line, lineWidth: 1))
    }
}

/// A slider over named steps (the desktop's ValueSlider for nits and n:1).
private struct StepSlider: View {
    let title: String
    let steps: [Int]
    let value: Int
    let shown: String
    let save: (Int) -> Void

    private var index: Double {
        Double(steps.indices.min { abs(steps[$0] - value) < abs(steps[$1] - value) } ?? 0)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack {
                Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                Spacer()
                Text(shown).font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft)
            }
            Slider(value: Binding(get: { index }, set: { save(steps[min(max(Int($0.rounded()), 0), steps.count - 1)]) }),
                   in: 0...Double(steps.count - 1), step: 1).tint(Ct.buttonFrom)
        }
        .padding(.top, 10)
    }
}

/**
 * The stream menu's part, as the desktop's: Quality (without Fast), Placebo… with Custom, and
 * Smoother motion, each at once.
 */
struct StreamPictureMenu: View {
    @State private var preset = RenderSettings.preset
    @State private var smooth = RenderSettings.smooth
    @State private var custom = false

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("Picture quality").font(Ct.font(12, .bold)).foregroundColor(Ct.heading)
            Flow(spacing: 6) {
                let quality = Array(RenderSettings.presetNames.dropFirst())
                MorePick(quality[max(preset - 1, 0)], quality) { i in
                    preset = i + 1
                    RenderSettings.preset = i + 1
                }
                if preset == RenderSettings.custom {
                    Button("Placebo…") { custom = true }.buttonStyle(SmallButton(primary: false))
                }
                Menu {
                    ForEach(Array(["Every picture as it comes, no delay", "Softer motion, almost no delay",
                                   "Moves like 60 from 30, about half a picture later"].enumerated()), id: \.offset) { i, detail in
                        Button {
                            smooth = i
                            RenderSettings.smooth = i
                        } label: {
                            if smooth == i { Label(motionNames[i], systemImage: "checkmark") } else { Text(motionNames[i]) }
                            Text(detail)
                        }
                    }
                } label: {
                    HStack(spacing: 6) {
                        Text("Smoother motion")
                        Image(systemName: "chevron.down").font(.system(size: 11, weight: .bold))
                    }
                    .font(Ct.font(14, .bold)).foregroundColor(.white)
                    .padding(.horizontal, 14).padding(.vertical, 8)
                    .background(Capsule().fill(smooth > 0 ? AnyShapeStyle(Ct.buttonGradient) : AnyShapeStyle(Ct.cardHigh)))
                    .overlay(Capsule().stroke(smooth > 0 ? Color.clear : Ct.lineStrong, lineWidth: 1))
                }
            }
        }
        .padding(.top, 12)
        .fullScreenCover(isPresented: $custom) { RendererSheet() }
    }
}

// ---- The custom renderer settings

/// The values written, observed: a change redraws the rows that depend on it.
private final class PlaceboValues: ObservableObject {
    @Published var values = RenderSettings.placeboAll()

    func shown(_ key: String) -> String { values[key] ?? RenderSettings.defaults[key] ?? "" }

    func write(_ key: String, _ value: String?) {
        values[key] = value
        RenderSettings.setPlacebo(key, value)
    }
}

/**
 * The desktop's Renderer dialog: its sections in a list beside the page where there is room (an
 * iPad), in a row of chips above it on an iPhone; Colour mapping's own page opens from its section.
 * Saved at once.
 */
struct RendererSheet: View {
    @Environment(\.dismiss) private var dismiss
    @StateObject private var model = PlaceboValues()
    @State private var pageId = "renderer"
    @State private var section = 0

    private var page: RenderSettings.Page? { RenderSettings.pages.first { $0.id == pageId } ?? RenderSettings.pages.first }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .center, spacing: 8) {
                VStack(alignment: .leading, spacing: 2) {
                    Text(page?.title ?? "Renderer").font(Ct.font(24, .heavy)).foregroundColor(Ct.text)
                    Text("Advanced picture processing. Changes are saved at once").font(Ct.font(12)).foregroundColor(Ct.textSoft)
                }
                Spacer(minLength: 8)
                if pageId != "renderer" {
                    Button("Back") { back() }.buttonStyle(SmallButton(primary: false))
                }
                Button("Done") { dismiss() }.buttonStyle(CtButtonStyle())
            }
            .padding(.horizontal, 20).padding(.top, 16).padding(.bottom, 8)
            if let page {
                let shown = min(max(section, 0), max(page.sections.count - 1, 0))
                GeometryReader { geo in
                    if geo.size.width >= 640 {
                        HStack(alignment: .top, spacing: 8) {
                            ScrollView {
                                VStack(spacing: 4) {
                                    ForEach(Array(page.sections.enumerated()), id: \.offset) { i, s in
                                        entry(s.title, current: i == shown, wide: true) { section = i }
                                    }
                                }
                                .padding(.leading, 12)
                            }
                            .frame(width: 220)
                            sectionPage(page.sections.indices.contains(shown) ? page.sections[shown] : nil)
                        }
                    } else {
                        VStack(spacing: 6) {
                            if page.sections.count > 1 {
                                ScrollView(.horizontal, showsIndicators: false) {
                                    HStack(spacing: 6) {
                                        ForEach(Array(page.sections.enumerated()), id: \.offset) { i, s in
                                            entry(s.title, current: i == shown, wide: false) { section = i }
                                        }
                                    }
                                    .padding(.horizontal, 16)
                                }
                            }
                            sectionPage(page.sections.indices.contains(shown) ? page.sections[shown] : nil)
                        }
                    }
                }
            } else {
                Text("This build of the app has no renderer.").font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(20)
                Spacer()
            }
        }
        .background(Ct.ground.ignoresSafeArea())
    }

    private func back() {
        if pageId != "renderer" {
            // Back to the section it opened from
            pageId = "renderer"
            section = RenderSettings.pages.first { $0.id == "renderer" }?.sections.firstIndex { s in
                s.groups.contains { g in g.rows.contains { $0.kind == "open" } }
            } ?? 0
        } else {
            dismiss()
        }
    }

    private func entry(_ title: String, current: Bool, wide: Bool, _ action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(title).font(Ct.font(14, .bold)).foregroundColor(current ? .white : Ct.textSoft).lineLimit(1)
                .padding(.horizontal, 14).padding(.vertical, wide ? 11 : 8)
                .frame(maxWidth: wide ? .infinity : nil, alignment: .leading)
                .background(RoundedRectangle(cornerRadius: wide ? 12 : 999).fill(current ? Ct.raised : wide ? Color.clear : Ct.cardHigh))
                .overlay(RoundedRectangle(cornerRadius: wide ? 12 : 999).stroke(current || !wide ? Ct.lineStrong : Color.clear, lineWidth: 1))
        }
        .buttonStyle(.plain)
    }

    @ViewBuilder private func sectionPage(_ s: RenderSettings.Section?) -> some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                if let s {
                    ForEach(Array(s.groups.enumerated()), id: \.offset) { _, g in
                        MoreSection(g.title, text: g.text) {
                            ForEach(Array(g.rows.enumerated()), id: \.offset) { _, row in
                                if RenderSettings.shown(row.when, model.shown) { rowView(row) }
                            }
                        }
                    }
                }
            }
            .frame(maxWidth: 720, alignment: .leading)
            .padding(.horizontal, 16).padding(.bottom, 24)
        }
    }

    @ViewBuilder private func rowView(_ row: RenderSettings.Row) -> some View {
        switch row.kind {
        case "choice":
            MoreOption(row.title, row.text) {
                let now = model.shown(row.key)
                MorePick(row.choices.first { $0.value == now }?.label ?? now, row.choices.map { $0.label }) { i in
                    let v = row.choices[i].value
                    model.write(row.key, v.isEmpty ? nil : v)
                }
            }
        case "toggle":
            MoreOption(row.title, row.text) {
                Toggle("", isOn: Binding(get: { model.shown(row.key) == "yes" }, set: { model.write(row.key, $0 ? "yes" : "no") }))
                    .labelsHidden().tint(Ct.buttonFrom)
            }
        case "amount", "count":
            AmountRow(row: row, shown: model.shown(row.key)) { model.write(row.key, $0) }
        case "note":
            Text(row.text).font(Ct.font(12)).foregroundColor(Ct.headingSoft).fixedSize(horizontal: false, vertical: true).padding(.vertical, 6)
        case "link":
            MoreOption(row.title, row.text) {
                if let url = URL(string: row.key) {
                    Link(row.title, destination: url).font(Ct.font(14, .bold)).foregroundColor(.white)
                        .padding(.horizontal, 14).padding(.vertical, 8)
                        .background(Capsule().fill(Ct.cardHigh)).overlay(Capsule().stroke(Ct.lineStrong, lineWidth: 1))
                }
            }
        case "open":
            MoreOption(row.title, row.text) {
                Button("Open…") { pageId = row.key; section = 0 }.buttonStyle(SmallButton(primary: false))
            }
        default:
            EmptyView()
        }
    }
}

/// A number as the desktop's: its range and steps, written with as many decimals; − and + for one step.
private struct AmountRow: View {
    let row: RenderSettings.Row
    let shown: String
    let save: (String) -> Void

    private var value: Double { Double(shown) ?? Double(row.def) ?? row.from }

    private func text(_ v: Double) -> String {
        row.kind == "count" ? String(Int(v.rounded())) : String(format: "%.\(row.decimals)f", locale: Locale(identifier: "en_US_POSIX"), v)
    }

    private func set(_ v: Double) {
        let stepped = row.from + ((v - row.from) / row.step).rounded() * row.step
        save(text(min(max(stepped, row.from), row.to)))
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack(spacing: 8) {
                VStack(alignment: .leading, spacing: 2) {
                    Text(row.title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    if !row.text.isEmpty { Text(row.text).font(Ct.font(12)).foregroundColor(Ct.textDim) }
                }
                Spacer(minLength: 8)
                Button("−") { set(value - row.step) }.buttonStyle(SmallButton(primary: false)).disabled(value <= row.from)
                Text(text(value)).font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft).frame(minWidth: 64)
                Button("+") { set(value + row.step) }.buttonStyle(SmallButton(primary: false)).disabled(value >= row.to)
            }
            // The slider over the whole range; − and + for single steps
            Slider(value: Binding(get: { min(max(value, row.from), row.to) }, set: { set($0) }), in: row.from...max(row.to, row.from + row.step))
                .tint(Ct.buttonFrom)
        }
        .padding(.vertical, 4)
    }
}

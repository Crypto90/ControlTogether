// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings, as the desktop app's for someone who joins: Picture, Sound, Controllers, Network &
// invites, and what this app is. Each change is kept at once; sound and rumble change at once in a
// session too, the network from the next join on.

import CTCore
import SwiftUI

/// What the settings keep (UserDefaults).
final class AppSettings {
    private let d = UserDefaults.standard

    init() {
        d.register(defaults: ["vol_game": 100, "vol_voice": 100, "vol_music": 80, "meet": true, "stun": "", "rumble_level": 3])
    }

    var gameVolume: Int { get { d.integer(forKey: "vol_game") } set { d.set(newValue, forKey: "vol_game") } }
    var voiceVolume: Int { get { d.integer(forKey: "vol_voice") } set { d.set(newValue, forKey: "vol_voice") } }
    var musicVolume: Int { get { d.integer(forKey: "vol_music") } set { d.set(newValue, forKey: "vol_music") } }
    /// Network & invites: the meeting point, and the STUN server ("" the default, "off", or one's own).
    var meet: Bool { get { d.bool(forKey: "meet") } set { d.set(newValue, forKey: "meet") } }
    var stun: String { get { d.string(forKey: "stun") ?? "" } set { d.set(newValue, forKey: "stun") } }
    /// How strongly the controller rumbles: 0 off … 3 normal … 5 very strong (the desktop's levels).
    var rumbleLevel: Int { get { d.integer(forKey: "rumble_level") } set { d.set(max(0, min(5, newValue)), forKey: "rumble_level") } }

    static let rumbleNames = ["Off", "Very weak", "Weak", "Normal", "Strong", "Very strong"]

    /// A rumble value (0...255) at one of the levels: as the desktop app scales it.
    static func rumble(_ level: Int, _ value: Int) -> Int {
        let v: Int
        switch level {
        case 0: v = 0
        case 1: v = value / 5
        case 2: v = value / 2
        case 4: v = value * 2
        case 5: v = value * 5
        default: v = value
        }
        if value > 0 && level > 0 && v == 0 { return 1 }
        return min(255, v)
    }
}

/// The controller in hand, for the test: only while the settings are shown.
private final class PadWatch: ObservableObject {
    @Published var state = PadState()
    @Published var name = ""
    @Published var kind = Int32(CT_CONTROLLER_NONE)
    private weak var pads: Pads?

    func start(_ pads: Pads) {
        self.pads = pads
        name = pads.name
        kind = pads.kind
        pads.onTest = { [weak self, weak pads] s in
            DispatchQueue.main.async {
                self?.state = s
                self?.name = pads?.name ?? ""
                self?.kind = pads?.kind ?? Int32(CT_CONTROLLER_NONE)
            }
        }
    }

    func stop() { pads?.onTest = nil }
}

struct SettingsView: View {
    @EnvironmentObject var model: AppModel
    @StateObject private var watch = PadWatch()
    @State private var game = 100.0
    @State private var voices = 100.0
    @State private var music = 80.0
    @State private var rumble = 3
    @State private var meet = true
    @State private var stun = ""
    @State private var own = ""
    @State private var ownOpen = false
    @State private var ownError = ""

    var body: some View {
        ScrollViewReader { scroll in
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                HStack(alignment: .center) {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Settings").font(Ct.font(28, .heavy)).foregroundColor(Ct.text)
                        Text("Kept on this device. Sound and rumble change at once.").font(Ct.font(14)).foregroundColor(Ct.textSoft)
                    }
                    Spacer(minLength: 8)
                    Button("Done") { model.settingsOpen = false }.buttonStyle(CtButtonStyle())
                }
                .padding(.top, 18)

                group("Picture") {
                    option("Picture size", "Auto takes the smaller picture when the connection is too slow for the original.") {
                        HStack(spacing: 6) {
                            ForEach([(0, "Auto"), (1, "Original"), (2, "Smaller")], id: \.0) { choice, label in
                                Button(label) { model.picture = choice }.buttonStyle(SmallButton(primary: model.picture == choice))
                            }
                        }
                    }
                    if model.session != nil { note("The picture size changes at the next join.") }
                }

                group("Sound") {
                    volume("Game sound", "What the console or computer plays.", $game) { model.settings.gameVolume = $0 }
                    volume("Voices", "Everyone in the voice chat.", $voices) { model.settings.voiceVolume = $0 }
                    volume("Room music", "The music the host plays to the room.", $music) { model.settings.musicVolume = $0 }
                }

                Color.clear.frame(height: 0).id("controllers")
                group("Controllers") {
                    option("Test", watch.name.isEmpty ? "Press a button or move a stick on your controller." : watch.name) { EmptyView() }
                    PadTestView(pad: watch.state, kind: watch.kind)
                    option("Rumble strength", "How strongly your controller rumbles when the game asks for it.") {
                        HStack(spacing: 10) {
                            Button("−") { rumble -= 1; model.settings.rumbleLevel = rumble }
                                .buttonStyle(SmallButton(primary: false)).disabled(rumble <= 0)
                            Text(AppSettings.rumbleNames[rumble]).font(Ct.font(14, .bold)).foregroundColor(Ct.text).frame(width: 96)
                            Button("+") { rumble += 1; model.settings.rumbleLevel = rumble }
                                .buttonStyle(SmallButton(primary: false)).disabled(rumble >= 5)
                            Button("Try") { model.tryRumble() }.buttonStyle(SmallButton(primary: false)).disabled(rumble == 0)
                        }
                    }
                }

                group("Network & invites") {
                    option("Meeting point", meet
                           ? "Lets you in without a forwarded port on your friend's side. Each side leaves a short sealed note with its address there; nothing else passes through it."
                           : "Off: you join only through the address in the invite, so your friend needs a forwarded port.") {
                        Toggle("", isOn: $meet).labelsHidden().tint(Ct.buttonFrom)
                            .onChange(of: meet) { model.settings.meet = $0 }
                    }
                    option("Address lookup (STUN)", stun == "off"
                           ? "Never asked: your internet address is not looked up, so only the invite's address is tried."
                           : !stun.isEmpty ? "Your own server: \(stun)"
                           : "Asked only for your internet address, so the meeting point can connect you. Google's, then Cloudflare's.") {
                        HStack(spacing: 6) {
                            Button("Default") { setStun(""); ownOpen = false }.buttonStyle(SmallButton(primary: stun.isEmpty && !ownOpen))
                            Button("Never") { setStun("off"); ownOpen = false }.buttonStyle(SmallButton(primary: stun == "off"))
                            Button("Use my own…") { ownOpen = true }.buttonStyle(SmallButton(primary: ownOpen))
                        }
                    }
                    if ownOpen {
                        HStack(spacing: 8) {
                            TextField("", text: $own, prompt: Text("host:port").foregroundColor(Ct.textDim))
                                .font(Ct.font(15)).foregroundColor(Ct.text)
                                .textInputAutocapitalization(.never).autocorrectionDisabled().keyboardType(.URL)
                                .padding(.horizontal, 12).padding(.vertical, 10)
                                .background(RoundedRectangle(cornerRadius: 10).fill(Ct.field))
                                .overlay(RoundedRectangle(cornerRadius: 10).stroke(Ct.lineStrong, lineWidth: 1))
                                .onSubmit { saveOwn() }
                                .onChange(of: own) { _ in ownError = "" }
                            Button("Use") { saveOwn() }.buttonStyle(SmallButton(primary: true))
                        }
                        .padding(.top, 4)
                        if !ownError.isEmpty {
                            Text(ownError).font(Ct.font(12)).foregroundColor(Ct.bad).padding(.top, 6)
                        }
                    }
                    if model.session != nil { note("Network settings count from the next join.") }
                }

                group("About") {
                    let version = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? ""
                    Text("ControlTogether \(version)").font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text("Core \(String(cString: ct_version())) · free software under the GNU AGPL 3.0")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).padding(.top, 2)
                    HStack(spacing: 8) {
                        Link("controltogether.com", destination: URL(string: "https://controltogether.com")!)
                            .buttonStyle(SmallButton(primary: false))
                        Link("Source code", destination: URL(string: "https://github.com/Crypto90/ControlTogether")!)
                            .buttonStyle(SmallButton(primary: false))
                    }
                    .padding(.top, 12)
                }
            }
            .frame(maxWidth: 720)
            .padding(.horizontal, 20)
            .padding(.bottom, 28)
            .frame(maxWidth: .infinity)
        }
        .background(LinearGradient(colors: [Ct.ground, Ct.field], startPoint: .top, endPoint: .bottom).ignoresSafeArea())
        .onAppear {
            // The tests' way to the controllers' part
            if CommandLine.arguments.contains("--settings-controllers") {
                DispatchQueue.main.async { scroll.scrollTo("controllers", anchor: .top) }
            }
        }
        }
        .onAppear {
            let s = model.settings
            game = Double(s.gameVolume); voices = Double(s.voiceVolume); music = Double(s.musicVolume)
            rumble = s.rumbleLevel; meet = s.meet; stun = s.stun
            own = s.stun == "off" ? "" : s.stun
            ownOpen = !s.stun.isEmpty && s.stun != "off"
            watch.start(model.pads)
        }
        .onDisappear { watch.stop() }
    }

    private func setStun(_ value: String) {
        stun = value
        model.settings.stun = value
        ownError = ""
    }

    private func saveOwn() {
        let t = own.trimmingCharacters(in: .whitespaces)
        if ct_stun_check(t) != 0 { setStun(t) }
        else { ownError = "That is no server address. Write it as host:port, such as stun.example.org:3478." }
    }

    private func group<Content: View>(_ title: String, @ViewBuilder _ content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(title.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8).padding(.bottom, 10)
            CtCard { content() }
        }
    }

    /// One option: a clear title, a line that explains it, and its control.
    private func option<Control: View>(_ title: String, _ text: String, @ViewBuilder _ control: () -> Control) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
            Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
            control().padding(.top, 8)
        }
        .padding(.vertical, 6)
    }

    private func note(_ text: String) -> some View {
        Text(text).font(Ct.font(12)).foregroundColor(Ct.headingSoft).padding(.top, 8)
    }

    private func volume(_ title: String, _ text: String, _ value: Binding<Double>, save: @escaping (Int) -> Void) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    Text(title).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                    Text(text).font(Ct.font(12)).foregroundColor(Ct.textDim)
                }
                Spacer()
                Text(value.wrappedValue < 0.5 ? "Off" : "\(Int(value.wrappedValue.rounded())) %").font(Ct.font(14, .bold)).foregroundColor(Ct.headingSoft)
            }
            Slider(value: value, in: 0...100, step: 1).tint(Ct.buttonFrom)
                .onChange(of: value.wrappedValue) { v in
                    save(Int(v.rounded()))
                    model.applyVolumes()
                }
        }
        .padding(.vertical, 4)
    }
}

/// A smaller button of the app's, for choices within a card.
private struct SmallButton: ButtonStyle {
    var primary = true
    @Environment(\.isEnabled) private var enabled
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(Ct.font(14, .bold))
            .foregroundColor(enabled ? .white : Ct.textDim)
            .padding(.horizontal, 14)
            .padding(.vertical, 8)
            .background(Capsule().fill(primary && enabled ? AnyShapeStyle(Ct.buttonGradient) : AnyShapeStyle(Ct.cardHigh)))
            .overlay(Capsule().stroke(primary && enabled ? Color.clear : Ct.lineStrong, lineWidth: 1))
            .opacity(configuration.isPressed ? 0.8 : 1)
    }
}

/// What the app reads from the controller in hand: its buttons light up, the sticks and triggers move.
private struct PadTestView: View {
    let pad: PadState
    let kind: Int32

    private func b<T: BinaryInteger>(_ v: T) -> UInt32 { UInt32(v) }

    var body: some View {
        let xbox = kind == Int32(CT_CONTROLLER_XBOX) || kind == Int32(CT_CONTROLLER_OTHER)
        let names: [(UInt32, String)] = xbox ? [
            (b(CT_BUTTON_CROSS), "A"), (b(CT_BUTTON_CIRCLE), "B"), (b(CT_BUTTON_SQUARE), "X"), (b(CT_BUTTON_TRIANGLE), "Y"),
            (b(CT_BUTTON_L1), "LB"), (b(CT_BUTTON_R1), "RB"), (b(CT_BUTTON_L3), "LS"), (b(CT_BUTTON_R3), "RS"),
            (b(CT_BUTTON_SHARE), "View"), (b(CT_BUTTON_OPTIONS), "Menu"), (b(CT_BUTTON_PS), "Guide"),
        ] : [
            (b(CT_BUTTON_CROSS), "✕"), (b(CT_BUTTON_CIRCLE), "○"), (b(CT_BUTTON_SQUARE), "□"), (b(CT_BUTTON_TRIANGLE), "△"),
            (b(CT_BUTTON_L1), "L1"), (b(CT_BUTTON_R1), "R1"), (b(CT_BUTTON_L3), "L3"), (b(CT_BUTTON_R3), "R3"),
            (b(CT_BUTTON_SHARE), kind == Int32(CT_CONTROLLER_DUALSENSE) ? "Create" : "Share"), (b(CT_BUTTON_OPTIONS), "Options"),
            (b(CT_BUTTON_TOUCHPAD), "Touchpad"), (b(CT_BUTTON_PS), "PS"),
        ]
        let arrows: [(UInt32, String)] = [(b(CT_BUTTON_DPAD_UP), "↑"), (b(CT_BUTTON_DPAD_DOWN), "↓"), (b(CT_BUTTON_DPAD_LEFT), "←"), (b(CT_BUTTON_DPAD_RIGHT), "→")]
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 14) {
                stick(pad.lx, pad.ly, pressed: pad.buttons & UInt32(CT_BUTTON_L3) != 0)
                VStack(spacing: 8) {
                    trigger(xbox ? "LT" : "L2", pad.l2)
                    trigger(xbox ? "RT" : "R2", pad.r2)
                }
                stick(pad.rx, pad.ry, pressed: pad.buttons & UInt32(CT_BUTTON_R3) != 0)
            }
            Flow(spacing: 6) {
                ForEach(Array((arrows + names).enumerated()), id: \.offset) { _, item in
                    key(item.1, down: pad.buttons & item.0 != 0)
                }
            }
        }
        .padding(14)
        .background(RoundedRectangle(cornerRadius: 14).fill(Ct.field))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.line, lineWidth: 1))
    }

    private func key(_ label: String, down: Bool) -> some View {
        Text(label).font(Ct.font(12, .bold)).foregroundColor(down ? .white : Ct.textSoft)
            .padding(.horizontal, 11).padding(.vertical, 5)
            .background(Capsule().fill(down ? Ct.focus.opacity(0.22) : Ct.raised))
            .overlay(Capsule().stroke(down ? Ct.focus : Ct.lineStrong, lineWidth: 1))
    }

    private func trigger(_ label: String, _ value: UInt8) -> some View {
        HStack(spacing: 6) {
            Text(label).font(Ct.font(12, .bold)).foregroundColor(Ct.textSoft).frame(width: 26, alignment: .leading)
            GeometryReader { geo in
                ZStack(alignment: .leading) {
                    Capsule().fill(Ct.raised)
                    Capsule().fill(Ct.buttonGradient).frame(width: geo.size.width * CGFloat(value) / 255)
                }
            }
            .frame(height: 8)
        }
    }

    private func stick(_ x: Int16, _ y: Int16, pressed: Bool) -> some View {
        ZStack {
            Circle().fill(Ct.raised)
            Circle().stroke(pressed ? Ct.focus : Ct.lineStrong, lineWidth: 1.5)
            Circle().fill(pressed ? Ct.focus : Color.white).frame(width: 12, height: 12)
                .offset(x: CGFloat(x) / 32767 * 22, y: CGFloat(y) / 32767 * 22)
        }
        .frame(width: 64, height: 64)
    }
}

/// Lays its children in rows, as many as fit, then the next row.
private struct Flow: Layout {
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

// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the session settings show over the game (SessionSettings.swift): the stop question of
// Closing the stream, Reconnect by itself's note, On this device's note, the teach dialog, and the
// controller's way around the stream menu (iOS moves no focus with a controller by itself).

import CTCore
import GameController
import SwiftUI

// ==================================================================== the controller in the menu

/**
 The stream menu opened from the controller (Stream menu on the controller), moved around with it as
 on the desktop: the D-pad or the left stick go from button to button, Cross presses, Circle goes
 back. Buttons take part with padFocus; a box over the menu (the stop question) is a layer above it.
 */
final class PadFocus: ObservableObject {
    static let shared = PadFocus()
    @Published private(set) var focused: String?
    private struct Item {
        var frame: CGRect
        var layer: Int
        var action: () -> Void
    }
    private var items: [String: Item] = [:]
    private var backs: [Int: () -> Void] = [:]

    func register(_ id: String, layer: Int, frame: CGRect, action: @escaping () -> Void) {
        items[id] = Item(frame: frame, layer: layer, action: action)
    }

    func unregister(_ id: String) {
        items[id] = nil
        if focused == id { focused = nil }
    }

    /// What Circle does on a layer (nil: nothing).
    func setBack(_ layer: Int, _ f: (() -> Void)?) { backs[layer] = f }

    private var top: Int { items.values.map(\.layer).max() ?? 0 }
    private var shown: [(id: String, frame: CGRect)] {
        let t = top
        return items.filter { $0.value.layer == t }.map { (id: $0.key, frame: $0.value.frame) }
    }

    /// The first button (top left) lit.
    func focusFirst() {
        focused = shown.min { a, b in abs(a.frame.minY - b.frame.minY) > 4 ? a.frame.minY < b.frame.minY : a.frame.minX < b.frame.minX }?.id
    }

    func clear() { focused = nil }

    /// To the nearest button that way (dx, dy: -1, 0 or 1).
    func move(_ dx: CGFloat, _ dy: CGFloat) {
        let list = shown
        guard let id = focused, let cur = list.first(where: { $0.id == id }) else { focusFirst(); return }
        var best: (id: String, score: CGFloat)?
        for item in list where item.id != cur.id {
            let ox = item.frame.midX - cur.frame.midX, oy = item.frame.midY - cur.frame.midY
            let along = ox * dx + oy * dy
            guard along > 4 else { continue }
            let score = along + (abs(ox * dy) + abs(oy * dx)) * 2
            if best == nil || score < best!.score { best = (item.id, score) }
        }
        if let best { focused = best.id }
    }

    func press() {
        guard let id = focused, let item = items[id], item.layer == top else { return }
        item.action()
    }

    func back() { backs[top]?() }
}

private struct PadFocusable: ViewModifier {
    let id: String
    let layer: Int
    let action: () -> Void
    @ObservedObject private var focus = PadFocus.shared

    func body(content: Content) -> some View {
        content
            .overlay(Capsule().stroke(Ct.focus, lineWidth: 2.5).padding(-4).opacity(focus.focused == id ? 1 : 0).allowsHitTesting(false))
            .background(GeometryReader { g in
                Color.clear
                    .onAppear { focus.register(id, layer: layer, frame: g.frame(in: .global), action: action) }
                    .onChange(of: g.frame(in: .global)) { focus.register(id, layer: layer, frame: $0, action: action) }
            })
            .onDisappear { focus.unregister(id) }
    }
}

extension View {
    /// The controller reaches this button in the stream menu (PadFocus); `id` stays the same while its words change.
    func padFocus(_ id: String, layer: Int = 0, _ action: @escaping () -> Void) -> some View {
        modifier(PadFocusable(id: id, layer: layer, action: action))
    }
}

/// The app's button, reached with the controller too.
struct PadButton: View {
    let title: String
    var primary = true
    let id: String
    var layer = 0
    let action: () -> Void

    init(_ title: String, primary: Bool = true, id: String, layer: Int = 0, action: @escaping () -> Void) {
        self.title = title
        self.primary = primary
        self.id = id
        self.layer = layer
        self.action = action
    }

    var body: some View {
        Button(title, action: action).buttonStyle(CtButtonStyle(primary: primary)).padFocus(id, layer: layer, action)
    }
}

// ==================================================================== Closing the stream

/**
 Closing the stream with Ask me (General › When a session ends): one's own console, or as a guest
 the host's where the host lets us decide (its Last one out may rest it). The desktop's
 SessionStopDialog: the session ends either way; Back keeps playing.
 */
struct StopAsk: Equatable {
    let guest: Bool
    let alone: Bool
    let hostName: String
    let consoleName: String
}

struct StopDialog: View {
    let ask: StopAsk
    let rest: () -> Void
    let leave: () -> Void
    let keepPlaying: () -> Void

    var body: some View {
        let host = ask.hostName
        let kicker = ask.guest ? (host.isEmpty ? "Leaving the room" : "Leaving \(host)’s room") : "Ending the session"
        let title = ask.guest ? (host.isEmpty ? "Put the host’s console into rest mode?" : "Put \(host)’s console into rest mode?")
            : "Put \(ask.consoleName) into rest mode?"
        let text = !ask.guest ? "The session ends either way. In rest mode the console uses little power, and this app wakes it the next time you play."
            : ask.alone ? "You’re the last one here. Rest mode ends the session for \(host.isEmpty ? "the host" : host) too."
            : "That ends the session for everybody in the room. Just leave, and the others play on without you."
        ZStack {
            Color.black.opacity(0.6).ignoresSafeArea().onTapGesture { keepPlaying() }
            VStack(alignment: .leading, spacing: 0) {
                Text("☾  " + kicker.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.headingSoft)
                Text(title).font(Ct.font(22, .bold)).foregroundColor(Ct.text).padding(.top, 4).fixedSize(horizontal: false, vertical: true)
                Text(text).font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 8).fixedSize(horizontal: false, vertical: true)
                Flow(spacing: 8) {
                    PadButton("Rest mode", id: "stop.rest", layer: 1, action: rest)
                    PadButton(ask.guest && !ask.alone ? "Just leave" : "Leave it on", primary: false, id: "stop.leave", layer: 1, action: leave)
                }
                .padding(.top, 18)
            }
            .padding(22)
            .frame(maxWidth: 480, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 22).stroke(ask.guest && !ask.alone ? Ct.wait.opacity(0.6) : Ct.lineStrong, lineWidth: 1))
            .padding(20)
        }
        .onAppear {
            PadFocus.shared.setBack(1, keepPlaying)
            DispatchQueue.main.async { PadFocus.shared.focusFirst() }
        }
        .onDisappear { PadFocus.shared.setBack(1, nil) }
    }
}

/// Reconnect by itself: what it waits for, and Leave (a guest) or Cancel (one's own console).
struct ReconnectNote: View {
    let text: String
    let button: String
    let stop: () -> Void
    var body: some View {
        ZStack {
            Ct.ground.opacity(0.9).ignoresSafeArea()
            VStack(spacing: 0) {
                ProgressView().tint(Ct.focus).scaleEffect(1.3)
                Text(text).font(Ct.font(17, .semibold)).foregroundColor(Ct.text).multilineTextAlignment(.center).padding(.top, 16)
                Button(button, action: stop).buttonStyle(CtButtonStyle(primary: false)).padding(.top, 16)
            }
            .padding(24)
            .frame(maxWidth: 480)
        }
    }
}

/**
 General › While streaming › On this device off, on one's own console or game computer: what it means
 here, over the black where the picture would be.
 */
struct PictureOffNote: View {
    let shared: Bool
    @ObservedObject private var settings = PlaySettings.shared

    init(shared: Bool) { self.shared = shared }

    var body: some View {
        let _ = settings.version
        let noPicture = PlaySettings.noPicture, noSound = PlaySettings.noSound
        if noPicture {
            ZStack {
                Color.black.ignoresSafeArea()
                VStack(spacing: 8) {
                    Text((noSound ? "The game is on your TV. This device sends your controller." : "The picture is switched off for this device.")
                         + (shared ? "\nFriends who join still get picture and sound." : ""))
                        .font(Ct.font(17, .semibold)).foregroundColor(Ct.text).multilineTextAlignment(.center)
                    Text("To get picture and sound back, switch them on under Settings › While streaming before you play.")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).multilineTextAlignment(.center)
                }
                .padding(24)
                .frame(maxWidth: 480)
            }
            .allowsHitTesting(false)
        } else if noSound {
            // Only the sound: a small note at the top, as the desktop's
            Text("Sound is switched off for this device").font(Ct.font(14, .semibold)).foregroundColor(.white)
                .padding(.horizontal, 14).padding(.vertical, 7)
                .background(Capsule().fill(Ct.card.opacity(0.9)))
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top).padding(.top, 14)
                .allowsHitTesting(false)
        }
    }
}

/// Over everything (RootView): the stop question, Reconnect by itself's note, the teach dialog.
struct SessionOverlays: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var teach = TeachPad.shared

    var body: some View {
        if let note = model.reconnectNote {
            ReconnectNote(text: note, button: model.reconnectGuest ? "Leave" : "Cancel") {
                if model.reconnectGuest { model.leave() } else { model.leaveConsole() }
            }
        }
        if let ask = model.stopAsk {
            StopDialog(ask: ask, rest: { model.stopAnswered(rest: true) }, leave: { model.stopAnswered(rest: false) },
                       keepPlaying: { model.stopAsk = nil })
        }
        if teach.step != nil { TeachPadOverlay() }
    }
}

// ==================================================================== Teach a controller its buttons

/**
 Controllers › Teach a controller its buttons, as the desktop's: "Press a button on the controller"
 picks the controller (or, for Reset…, gives it back the buttons it came with), then the dialog shows
 each PlayStation button with the controller's one or two that do it; tapping one waits for the
 button on the controller (Pads hands it every change first meanwhile).
 */
final class TeachPad: ObservableObject {
    static let shared = TeachPad()
    enum Step: Equatable {
        case waiting(reset: Bool)
        case told(title: String, text: String)
        case teaching(id: String, name: String)
    }
    @Published var step: Step?

    func start(reset: Bool) { step = .waiting(reset: reset) }
}

struct TeachPadOverlay: View {
    @ObservedObject private var teach = TeachPad.shared
    var body: some View {
        switch teach.step {
        case .waiting(let reset): TeachWaiting(reset: reset)
        case .told(let title, let text):
            TeachCard(title: title, text: text, kicker: "", busy: false, button: "OK") { teach.step = nil }
        case .teaching(let id, let name): TeachDialog(id: id, name: name).id(id)
        case nil: EmptyView()
        }
    }
}

/// Press a button on the controller: which one is taught (or reset).
private struct TeachWaiting: View {
    let reset: Bool
    var body: some View {
        TeachCard(title: "Press a button on the controller",
                  text: reset ? "Any button on the controller that should get back the buttons it came with."
                      : "Any button on the controller you want to teach. Then you show it which button is which.",
                  kicker: "", busy: true, button: "Cancel") { TeachPad.shared.step = nil }
            .onAppear {
                PadCapture.listen("waiting") { c, p in
                    guard !PadCapture.active(p, whole: false).isEmpty else { return true }
                    let id = PadMap.id(of: c)
                    let t = TeachPad.shared
                    if !reset {
                        t.step = .teaching(id: id, name: c.vendorName ?? "")
                    } else if PlaySettings.mapping(id).isEmpty {
                        t.step = .told(title: "Nothing to reset", text: "This controller was never taught here: it has the buttons it came with.")
                    } else {
                        PlaySettings.setMapping(id, "")
                        t.step = .told(title: "Its buttons are back", text: "The controller has the buttons it came with again.")
                    }
                    return true
                }
            }
            .onDisappear { PadCapture.stop("waiting") }
    }
}

/// What the dialog holds while it is open.
private final class TeachModel: ObservableObject {
    let id: String
    @Published var sticks: Bool
    @Published var sources: [Int: [String]]
    /// The slot waiting for a button: target, and 0 the first or 1 the second.
    @Published var asking: (target: Int, which: Int)?
    /// What was held already when the asking began, and since: only a new press counts.
    private var seen: Set<String> = []

    init(id: String) {
        self.id = id
        let start = PadMap.read(PlaySettings.mapping(id))
        sticks = start?.sticks ?? false
        sources = start?.sources ?? PadMap.standard()
    }

    private func whole(_ t: Int) -> Bool { (PadMap.lx...PadMap.ry).contains(t) }

    func ask(_ t: Int, _ which: Int) {
        asking = (t, which)
        let c = GCController.controllers().first { PadMap.id(of: $0) == id }
        seen = Set(c.map { PadCapture.active($0.physicalInputProfile, whole: whole(t)) } ?? [])
    }

    func take(_ c: GCController, _ p: GCPhysicalInputProfile) -> Bool {
        guard let a = asking else { return false } // the controller plays on meanwhile (the test)
        guard PadMap.id(of: c) == id else { return false }
        let t = a.target, which = a.which
        let now = PadCapture.active(p, whole: whole(t))
        let fresh = now.filter { !seen.contains($0) }
        seen = Set(now)
        guard let src = fresh.first else { return true }
        var list = sources[t] ?? []
        if which == 0 {
            if list.isEmpty { list.append(src) } else { list[0] = src }
        } else {
            if list.count < 2 { list.append(src) } else { list[1] = src }
        }
        var out: [String] = []
        for s in list where !out.contains(s) { out.append(s) }
        sources[t] = out
        asking = nil
        return true
    }

    func clear() {
        guard let a = asking else { return }
        var list = sources[a.target] ?? []
        if a.which < list.count { list.remove(at: a.which) }
        sources[a.target] = list
        asking = nil
    }

    func save() {
        var keep: [Int: [String]] = [:]
        for t in PadMap.targets(sticks) { if let list = sources[t], !list.isEmpty { keep[t] = list } }
        PlaySettings.setMapping(id, PadMap(sticks: sticks, sources: keep).text)
    }
}

/// The dialog: the controller's buttons for each PlayStation one, the sticks and L2 / R2 with the switch.
private struct TeachDialog: View {
    let name: String
    @StateObject private var model: TeachModel

    init(id: String, name: String) {
        self.name = name
        _model = StateObject(wrappedValue: TeachModel(id: id))
    }

    var body: some View {
        ZStack {
            LinearGradient(colors: [Ct.ground, Ct.field], startPoint: .top, endPoint: .bottom).ignoresSafeArea()
            ScrollView {
                VStack(alignment: .leading, spacing: 8) {
                    HStack(alignment: .center) {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("Teach a controller its buttons").font(Ct.font(24, .heavy)).foregroundColor(Ct.text)
                            if !name.isEmpty { Text(name).font(Ct.font(14)).foregroundColor(Ct.textSoft) }
                        }
                        Spacer(minLength: 8)
                        Flow(spacing: 6) {
                            Button("Cancel") { TeachPad.shared.step = nil }.buttonStyle(SmallButton(primary: false))
                            Button("Save the buttons") { model.save(); TeachPad.shared.step = nil }.buttonStyle(SmallButton(primary: true))
                        }
                    }
                    .padding(.top, 18)
                    Text("CONTROLLER").font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8)
                    CtCard {
                        MoreSwitch(title: "Also the sticks and L2 / R2", text: "Teaches the sticks and the analogue triggers as well.", on: $model.sticks)
                    }
                    Text("BUTTONS").font(Ct.font(12, .bold)).foregroundColor(Ct.heading).padding(.top, 8)
                    Text("Tap a button, then press the one on your controller that should do it. A second one is optional. Save at the top right.")
                        .font(Ct.font(12)).foregroundColor(Ct.textDim).fixedSize(horizontal: false, vertical: true)
                    LazyVGrid(columns: [GridItem(.adaptive(minimum: 260), spacing: 10)], spacing: 8) {
                        ForEach(PadMap.targets(model.sticks), id: \.self) { t in
                            let list = model.sources[t] ?? []
                            VStack(alignment: .leading, spacing: 6) {
                                Text(PadMap.names[t]).font(Ct.font(15, .semibold)).foregroundColor(Ct.text)
                                Flow(spacing: 6) {
                                    Button(list.count > 0 ? PadCapture.shown(list[0]) : "Not set") { model.ask(t, 0) }.buttonStyle(SmallButton(primary: false))
                                    Button(list.count > 1 ? PadCapture.shown(list[1]) : "Add") { model.ask(t, 1) }.buttonStyle(SmallButton(primary: false))
                                }
                            }
                            .padding(.horizontal, 14).padding(.vertical, 10)
                            .frame(maxWidth: .infinity, alignment: .leading)
                            .background(RoundedRectangle(cornerRadius: 14).fill(Ct.card))
                            .overlay(RoundedRectangle(cornerRadius: 14).stroke(Ct.line, lineWidth: 1))
                        }
                    }
                }
                .frame(maxWidth: 980)
                .padding(.horizontal, 20)
                .padding(.bottom, 28)
                .frame(maxWidth: .infinity)
            }
            if let asking = model.asking {
                let buttonName = PadMap.names[asking.target]
                let set = (model.sources[asking.target] ?? []).count > asking.which
                TeachCard(title: asking.which == 0 ? "Press the button for \(buttonName)" : "Press a second button for \(buttonName)",
                          text: "Press the button on your \(name.isEmpty ? "controller" : name) that should be \(buttonName), or cancel.",
                          kicker: "Controller buttons", busy: true, button: "Cancel",
                          clear: set ? model.clear : nil) { model.asking = nil }
            }
        }
        .onAppear { PadCapture.listen("teaching") { [weak m = model] c, p in m?.take(c, p) ?? false } }
        .onDisappear { PadCapture.stop("teaching") }
    }
}

/// A box over everything in the look of the others: what to do, waiting for a button, its buttons.
private struct TeachCard: View {
    let title: String
    let text: String
    let kicker: String
    let busy: Bool
    let button: String
    /// A phone has no Delete key for it: clearing the slot is a button here.
    var clear: (() -> Void)?
    let action: () -> Void

    init(title: String, text: String, kicker: String, busy: Bool, button: String, clear: (() -> Void)? = nil, action: @escaping () -> Void) {
        self.title = title
        self.text = text
        self.kicker = kicker
        self.busy = busy
        self.button = button
        self.clear = clear
        self.action = action
    }

    var body: some View {
        ZStack {
            Color.black.opacity(0.6).ignoresSafeArea()
            VStack(alignment: .leading, spacing: 0) {
                if !kicker.isEmpty { Text(kicker.uppercased()).font(Ct.font(12, .bold)).foregroundColor(Ct.headingSoft) }
                Text(title).font(Ct.font(22, .bold)).foregroundColor(Ct.text).padding(.top, 2).fixedSize(horizontal: false, vertical: true)
                Text(text).font(Ct.font(14)).foregroundColor(Ct.textSoft).padding(.top, 6).fixedSize(horizontal: false, vertical: true)
                if busy {
                    HStack(spacing: 10) {
                        ProgressView().tint(Ct.focus)
                        Text("Waiting for a button…").font(Ct.font(12)).foregroundColor(Ct.textDim)
                    }
                    .padding(.top, 14)
                }
                Flow(spacing: 8) {
                    Button(button, action: action).buttonStyle(CtButtonStyle(primary: !busy))
                    if let clear { Button("Clear", action: clear).buttonStyle(CtButtonStyle(primary: false)) }
                }
                .padding(.top, 16)
            }
            .padding(22)
            .frame(maxWidth: 460, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 22).fill(Ct.card))
            .overlay(RoundedRectangle(cornerRadius: 22).stroke(Ct.lineStrong, lineWidth: 1))
            .padding(20)
        }
    }
}

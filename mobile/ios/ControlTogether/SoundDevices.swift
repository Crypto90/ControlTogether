// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Speakers and microphone, as the desktop's Settings › Sound & Wi-Fi › Devices (also for the voice
// chat). iOS lets an app choose its microphone (the iPhone's, a headset's, Bluetooth, USB); where
// the sound goes, iOS chooses with the system's own list (AirPlay, Bluetooth, the speaker), which
// the Speakers row opens, and an app may only ask for the built-in speaker instead of the earpiece.
// Audio.swift asks here each time it starts its sound; a change counts at once.

import AVFoundation
import AVKit
import SwiftUI

enum SoundDevices {
    private static var d: UserDefaults { .standard }

    /// The microphone's port (its UID); "" the system's default.
    static var microphone: String {
        get { d.string(forKey: "sound_microphone") ?? "" }
        set { d.set(newValue, forKey: "sound_microphone"); apply() }
    }

    /// Speakers: "" the system's default (as iOS routes it), "speaker" this iPhone's or iPad's own speaker.
    static var speakers: String {
        get { d.string(forKey: "sound_speakers") ?? "" }
        set { d.set(newValue, forKey: "sound_speakers"); apply() }
    }

    /// The microphones iOS offers now: (UID, name).
    static var inputs: [(id: String, name: String)] {
        (AVAudioSession.sharedInstance().availableInputs ?? []).map { ($0.uid, $0.portName) }
    }

    /// Where the sound goes now, by name ("iPhone Speaker", "AirPods Pro").
    static var outputNow: String {
        AVAudioSession.sharedInstance().currentRoute.outputs.map(\.portName).joined(separator: ", ")
    }

    /// The choices on the running audio session (Audio.swift calls it after starting it; a change here, again).
    static func apply(_ session: AVAudioSession = .sharedInstance()) {
        let recording = session.category == .playAndRecord
        if recording {
            let port = microphone.isEmpty ? nil : session.availableInputs?.first { $0.uid == microphone }
            try? session.setPreferredInput(port)
            try? session.overrideOutputAudioPort(speakers == "speaker" ? .speaker : .none)
        }
    }
}

/** iOS's own list of where the sound goes (AirPlay, Bluetooth, the speaker), as a button. */
struct RoutePicker: UIViewRepresentable {
    func makeUIView(context: Context) -> AVRoutePickerView {
        let v = AVRoutePickerView()
        v.tintColor = UIColor(Ct.text)
        v.activeTintColor = UIColor(Ct.focus)
        v.prioritizesVideoDevices = false
        return v
    }

    func updateUIView(_ uiView: AVRoutePickerView, context: Context) {}
}

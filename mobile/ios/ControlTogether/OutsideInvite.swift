// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// An invite that came from outside the app: a link in a browser or a chat, a QR code, Shortcuts. The app
// shows whose session it is, where that is known, and asks first; it joins with the microphone and the webcam
// off, unless one joins with them on. The Android app asks with the same words (OutsideInvite.kt).

import SwiftUI

struct OutsideInvite: Equatable {
    /// What is joined after the question: an invite, a supporter's room link, the link of a viewer queue.
    let text: String
    /// Whose session it is ("" where nothing says it): from being there before (`known`), or as the invite says.
    var host = ""
    var known = false
    /// "ps5", "ps4", "xbox", "pc" or "", as the invite says.
    var console = ""
    /// The name of a supporter's room link, or "".
    var room = ""
    /// A streamer's viewer queue: in line first.
    var queue = false

    var title: String {
        if queue { return "Get in line to play?" }
        if !host.isEmpty { return "Join \(host)'s session?" }
        if !room.isEmpty { return "Join the room “\(room)”?" }
        return "Join this session?"
    }

    var join: String { queue ? "Get in line" : "Join" }

    /// Whether it is a link to the viewer queue `id`, which we came to by the room link with the name `by` ("" for a "#q=" link).
    func leads(to id: String, by: String) -> Bool {
        queue ? ViewerQueues.idIn(text) == id : !room.isEmpty && room == by
    }

    /// The other way in: with what Settings switch on at the start of a session ("" where that is nothing).
    func joinWith(microphone: Bool, webcam: Bool) -> String {
        if microphone && webcam { return "\(join) with microphone and webcam" }
        if microphone { return "\(join) with microphone" }
        return webcam ? "\(join) with webcam" : ""
    }

    /// `playing`: one's own console or game computer plays here, `session`: a friend's session does; they end first,
    /// for a room link once it leads somewhere.
    func words(webcam: Bool, playing: Bool, session: Bool) -> String {
        let whose: String
        if queue {
            whose = "The link leads to a streamer's line of viewers. When it is your turn, you join their session by yourself."
        } else if known {
            whose = "You were in this session before."
        } else if !host.isEmpty {
            let on = ["ps5": ", on a PS5", "ps4": ", on a PS4", "xbox": ", on an Xbox", "pc": ", on a computer"][console] ?? ""
            whose = "The invite says that it is from \(host)" + on + ". Anybody can write a name there."
        } else if !room.isEmpty {
            whose = "The link leads to whatever its owner hosts now, or to their line of viewers."
        } else {
            whose = "The invite does not say whose session it is."
        }
        let off = "Everybody there sees your name and your picture. "
            + (webcam ? "Your microphone and your webcam stay off until you switch them on." : "Your microphone stays off until you switch it on.")
        let ends: String
        if session {
            ends = !room.isEmpty ? "If somebody hosts there, you leave the session you are in now." : "You leave the session you are in now."
        } else if playing {
            ends = !room.isEmpty ? "If somebody hosts there, what you play here now ends." : "What you play here now ends."
        } else {
            ends = ""
        }
        return [whose, off, ends].filter { !$0.isEmpty }.joined(separator: "\n\n")
    }

    /// An invite, with what it says of itself and Recent sessions know of it.
    static func of(_ invite: String, recent: [Recent]) -> OutsideInvite {
        let says = inviteHost(invite)
        let before = recent.first { $0.invite == invite }?.host ?? ""
        return OutsideInvite(text: invite, host: before.isEmpty ? says.name : before, known: !before.isEmpty, console: says.console)
    }
}

extension DialogSpec {
    /// The question. `microphone` and `webcam`: what Settings switch on at the start of a session, which happens only
    /// with the answer that says so.
    static func outside(_ invite: OutsideInvite, microphone: Bool, webcam: Bool, playing: Bool, session: Bool,
                        onJoin: @escaping (_ quiet: Bool) -> Void, onClose: @escaping () -> Void) -> DialogSpec {
        let with = invite.joinWith(microphone: microphone, webcam: webcam)
        return DialogSpec(title: invite.title, text: invite.words(webcam: webcam, playing: playing, session: session), kicker: "Invite", icon: "people",
                          primary: invite.join, onPrimary: { onJoin(true) },
                          secondary: with.isEmpty ? nil : with, onSecondary: { onJoin(false) },
                          tertiary: "Not now", onTertiary: onClose, onDismiss: onClose, cancelIsSecondary: false, secondaryGlyph: false)
    }
}

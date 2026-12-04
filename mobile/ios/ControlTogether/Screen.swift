// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
import SwiftUI

/// The screen the app has now, in the desktop app's steps (gui/src/qml): one place for every layout's
/// decisions, the same as the Android app's (ui/Screen.kt). An iPad either way and in Split View, an
/// iPhone upright or sideways. Read it with `@Environment(\.ctScreen)`.
struct CtScreen: Equatable {
    var width: CGFloat
    var height: CGFloat
    /// Under 760: the desktop's compact header (MainView.qml), smaller margins.
    var compact: Bool { width < 760 }
    /// Under 600: one column (an iPhone upright); the desktop stacks its doors there.
    var narrow: Bool { width < 600 }
    /// Under 480 high: an iPhone sideways. Rows rather than stacks; panels at the side, full height.
    var short: Bool { height < 480 }
    /// From 860: Settings with its sidebar (SettingsView.qml); under it the desktop's icon rail; one column under 600.
    var sidebar: Bool { width >= 860 }
    /// From 900: Join's and Host's two columns (JoinDialog.qml, HostDialog.qml).
    var twoColumns: Bool { width >= 900 }
    /// From 800: the stream menu as the desktop's (top bar, room panel at the right, dock at the bottom); under it its narrow form.
    var menuWide: Bool { width >= 800 && !short }
    /// Console cards side by side from 1100, as the desktop's start page.
    var cardColumns: Int { width >= 1100 ? 2 : 1 }
    /// A phone-sized screen (its smaller side under 600), whichever way it is held.
    var phone: Bool { min(width, height) < 600 }
    /// Margins at the sides.
    var side: CGFloat { narrow ? 16 : compact ? 22 : 32 }
}

private struct CtScreenKey: EnvironmentKey {
    static let defaultValue = CtScreen(width: 390, height: 844)
}

extension EnvironmentValues {
    var ctScreen: CtScreen {
        get { self[CtScreenKey.self] }
        set { self[CtScreenKey.self] = newValue }
    }
}

extension View {
    /// The screen's size for everything inside (RootView).
    func providingCtScreen() -> some View {
        GeometryReader { geo in
            self.environment(\.ctScreen, CtScreen(width: geo.size.width, height: geo.size.height))
        }
    }
}

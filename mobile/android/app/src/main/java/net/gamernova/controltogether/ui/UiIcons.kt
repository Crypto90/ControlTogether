// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// Made by mobile/android/art/ui-icons.py from gui/res/ui: do not edit by hand.
package net.gamernova.controltogether.ui

/** A shape of an icon: its path in the 24 x 24 box, drawn as a line of that width, or filled (0). */
internal class IconShape(val path: String, val line: Float)

internal val UI_ICONS: Map<String, List<IconShape>> = mapOf(
    "people" to listOf(IconShape("M5.5 8.0a3.5 3.5 0 1 0 7.0 0a3.5 3.5 0 1 0 -7.0 0z", 2.0f), IconShape("M2.5 20a6.5 6.5 0 0 1 13 0", 2.0f), IconShape("M16 4.6a3.5 3.5 0 0 1 0 6.8M18 14.4a6.5 6.5 0 0 1 3.5 5.6", 2.0f)),
    "sliders" to listOf(IconShape("M4 6h9M17 6h3M4 12h3M11 12h9M4 18h11M19 18h1", 2.0f), IconShape("M13.0 6.0a2.0 2.0 0 1 0 4.0 0a2.0 2.0 0 1 0 -4.0 0z", 2.0f), IconShape("M7.0 12.0a2.0 2.0 0 1 0 4.0 0a2.0 2.0 0 1 0 -4.0 0z", 2.0f), IconShape("M15.0 18.0a2.0 2.0 0 1 0 4.0 0a2.0 2.0 0 1 0 -4.0 0z", 2.0f)),
    "play" to listOf(IconShape("M7 4.5v15l12-7.5z", 0.0f)),
    "heart" to listOf(IconShape("M12 20.5s-7.6-4.6-9.3-9.4A4.9 4.9 0 0 1 12 6.7a4.9 4.9 0 0 1 9.3 4.4c-1.7 4.8-9.3 9.4-9.3 9.4z", 0.0f)),
    "plus" to listOf(IconShape("M12 5v14M5 12h14", 3.0f)),
    "broadcast" to listOf(IconShape("M9.6 12.0a2.4 2.4 0 1 0 4.8 0a2.4 2.4 0 1 0 -4.8 0z", 2.0f), IconShape("M7.8 16.2a6 6 0 0 1 0-8.4M16.2 7.8a6 6 0 0 1 0 8.4M4.9 19.1a10 10 0 0 1 0-14.2M19.1 4.9a10 10 0 0 1 0 14.2", 2.0f)),
    "enter" to listOf(IconShape("M15 3h3a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2h-3", 2.0f), IconShape("M10 17l5-5-5-5", 2.0f), IconShape("M15 12H3", 2.0f)),
    "forward" to listOf(IconShape("M5 12h14M13 6l6 6-6 6", 2.4f)),
    "globe" to listOf(IconShape("M3.0 12.0a9.0 9.0 0 1 0 18.0 0a9.0 9.0 0 1 0 -18.0 0z", 2.0f), IconShape("M3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18", 2.0f)),
    "power" to listOf(IconShape("M12 3v8", 2.4f), IconShape("M6.3 6.8a8 8 0 1 0 11.4 0", 2.4f)),
    "key" to listOf(IconShape("M4.0 15.0a4.0 4.0 0 1 0 8.0 0a4.0 4.0 0 1 0 -8.0 0z", 2.0f), IconShape("m11 12 9-9M17 6l3 3M15 8l2 2", 2.0f)),
    "more" to listOf(IconShape("M3.2 12.0a1.8 1.8 0 1 0 3.6 0a1.8 1.8 0 1 0 -3.6 0z", 0.0f), IconShape("M10.2 12.0a1.8 1.8 0 1 0 3.6 0a1.8 1.8 0 1 0 -3.6 0z", 0.0f), IconShape("M17.2 12.0a1.8 1.8 0 1 0 3.6 0a1.8 1.8 0 1 0 -3.6 0z", 0.0f)),
    "back" to listOf(IconShape("M19 12H5M11 18l-6-6 6-6", 2.4f)),
    "search" to listOf(IconShape("M4.0 11.0a7.0 7.0 0 1 0 14.0 0a7.0 7.0 0 1 0 -14.0 0z", 2.4f), IconShape("m20 20-3.5-3.5", 2.4f)),
    "check" to listOf(IconShape("M20 6 9 17l-5-5", 3.2f)),
    "chevron-down" to listOf(IconShape("m6 9 6 6 6-6", 2.4f)),
    "chevron-right" to listOf(IconShape("m9 6 6 6-6 6", 2.0f)),
    "monitor" to listOf(IconShape("M4.5 4.0h15.0a2.0 2.0 0 0 1 2.0 2.0v9.0a2.0 2.0 0 0 1 -2.0 2.0h-15.0a2.0 2.0 0 0 1 -2.0 -2.0v-9.0a2.0 2.0 0 0 1 2.0 -2.0z", 2.0f), IconShape("M8 21h8M12 17v4", 2.0f)),
    "gauge" to listOf(IconShape("M4 18a9 9 0 1 1 16 0", 2.0f), IconShape("m12 14 4-5", 2.0f)),
    "speaker" to listOf(IconShape("M4 9v6h4l5 4V5L8 9z", 2.0f), IconShape("M16.5 8.5a5 5 0 0 1 0 7M19 6a8.5 8.5 0 0 1 0 12", 2.0f)),
    "gamepad" to listOf(IconShape("M7 7h10a5 5 0 0 1 4.9 6l-.8 4a2.6 2.6 0 0 1-4.6 1.1L14.8 16H9.2l-1.7 2.1A2.6 2.6 0 0 1 2.9 17l-.8-4A5 5 0 0 1 7 7z", 1.9f), IconShape("M8 10.5v3M6.5 12h3", 1.9f), IconShape("M15.5 11h.01M17.5 13h.01", 1.9f)),
    "keyboard" to listOf(IconShape("M4.5 6.0h15.0a2.0 2.0 0 0 1 2.0 2.0v8.0a2.0 2.0 0 0 1 -2.0 2.0h-15.0a2.0 2.0 0 0 1 -2.0 -2.0v-8.0a2.0 2.0 0 0 1 2.0 -2.0z", 2.0f), IconShape("M6 10h.01M10 10h.01M14 10h.01M18 10h.01M7 14h10", 2.0f)),
    "mic" to listOf(IconShape("M12.0 3.0h0.0a3.0 3.0 0 0 1 3.0 3.0v5.0a3.0 3.0 0 0 1 -3.0 3.0h-0.0a3.0 3.0 0 0 1 -3.0 -3.0v-5.0a3.0 3.0 0 0 1 3.0 -3.0z", 2.0f), IconShape("M5 11a7 7 0 0 0 14 0M12 18v3", 2.0f)),
    "layers" to listOf(IconShape("m12 3 9 5-9 5-9-5z", 2.0f), IconShape("m3 13 9 5 9-5", 2.0f)),
    "tv" to listOf(IconShape("M4.5 4.0h15.0a2.0 2.0 0 0 1 2.0 2.0v9.0a2.0 2.0 0 0 1 -2.0 2.0h-15.0a2.0 2.0 0 0 1 -2.0 -2.0v-9.0a2.0 2.0 0 0 1 2.0 -2.0z", 2.0f), IconShape("M8 21h8M12 17v4", 2.0f)),
    "console" to listOf(IconShape("M10.5 2.5h3.0a2.5 2.5 0 0 1 2.5 2.5v12.0a2.5 2.5 0 0 1 -2.5 2.5h-3.0a2.5 2.5 0 0 1 -2.5 -2.5v-12.0a2.5 2.5 0 0 1 2.5 -2.5z", 2.0f), IconShape("M6 21.5h12", 2.0f)),
    "copies" to listOf(IconShape("M6.0 4.0h8.0a2.0 2.0 0 0 1 2.0 2.0v8.0a2.0 2.0 0 0 1 -2.0 2.0h-8.0a2.0 2.0 0 0 1 -2.0 -2.0v-8.0a2.0 2.0 0 0 1 2.0 -2.0z", 2.0f), IconShape("M8 20h10a2 2 0 0 0 2-2V8", 2.0f)),
    "info" to listOf(IconShape("M3.0 12.0a9.0 9.0 0 1 0 18.0 0a9.0 9.0 0 1 0 -18.0 0z", 2.0f), IconShape("M12 11v5M12 8h.01", 2.0f)),
    "camera" to listOf(IconShape("M4.5 6.0h9.0a2.5 2.5 0 0 1 2.5 2.5v7.0a2.5 2.5 0 0 1 -2.5 2.5h-9.0a2.5 2.5 0 0 1 -2.5 -2.5v-7.0a2.5 2.5 0 0 1 2.5 -2.5z", 2.0f), IconShape("m16 10 6-3v10l-6-3", 2.0f)),
)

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
    "link" to listOf(IconShape("M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1", 2.2f), IconShape("M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1", 2.2f)),
    "search" to listOf(IconShape("M4.0 11.0a7.0 7.0 0 1 0 14.0 0a7.0 7.0 0 1 0 -14.0 0z", 2.4f), IconShape("m20 20-3.5-3.5", 2.4f)),
    "lock" to listOf(IconShape("M7.0 11.0h10.0a2.5 2.5 0 0 1 2.5 2.5v5.0a2.5 2.5 0 0 1 -2.5 2.5h-10.0a2.5 2.5 0 0 1 -2.5 -2.5v-5.0a2.5 2.5 0 0 1 2.5 -2.5z", 2.0f), IconShape("M8 11V7.5a4 4 0 0 1 8 0V11", 2.0f)),
    "door" to listOf(IconShape("M5 21V4.5A1.5 1.5 0 0 1 6.5 3h11A1.5 1.5 0 0 1 19 4.5V21M3 21h18", 2.0f), IconShape("M14.5 12h.01", 2.0f)),
    "eye" to listOf(IconShape("M2 12s3.6-7 10-7 10 7 10 7-3.6 7-10 7S2 12 2 12z", 2.0f), IconShape("M9.0 12.0a3.0 3.0 0 1 0 6.0 0a3.0 3.0 0 1 0 -6.0 0z", 2.0f)),
    "chat" to listOf(IconShape("M4 5h16a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H9l-5 4V6a1 1 0 0 1 1-1z", 2.0f)),
    "monitor" to listOf(IconShape("M4.5 4.0h15.0a2.0 2.0 0 0 1 2.0 2.0v9.0a2.0 2.0 0 0 1 -2.0 2.0h-15.0a2.0 2.0 0 0 1 -2.0 -2.0v-9.0a2.0 2.0 0 0 1 2.0 -2.0z", 2.0f), IconShape("M8 21h8M12 17v4", 2.0f)),
    "check" to listOf(IconShape("M20 6 9 17l-5-5", 3.2f)),
    "shield" to listOf(IconShape("M12 3 4.5 6v6c0 4.4 3.2 8.2 7.5 9 4.3-.8 7.5-4.6 7.5-9V6z", 2.0f)),
    "browser" to listOf(IconShape("M5.5 4.0h13.0a2.5 2.5 0 0 1 2.5 2.5v11.0a2.5 2.5 0 0 1 -2.5 2.5h-13.0a2.5 2.5 0 0 1 -2.5 -2.5v-11.0a2.5 2.5 0 0 1 2.5 -2.5z", 2.0f), IconShape("M3 9h18M6.5 6.5h.01M9.5 6.5h.01", 2.0f)),
    "moon" to listOf(IconShape("M20 14.5A8 8 0 1 1 9.5 4a6.5 6.5 0 0 0 10.5 10.5z", 2.0f)),
    "tv" to listOf(IconShape("M4.5 4.0h15.0a2.0 2.0 0 0 1 2.0 2.0v9.0a2.0 2.0 0 0 1 -2.0 2.0h-15.0a2.0 2.0 0 0 1 -2.0 -2.0v-9.0a2.0 2.0 0 0 1 2.0 -2.0z", 2.0f), IconShape("M8 21h8M12 17v4", 2.0f)),
    "refresh" to listOf(IconShape("M20 11a8 8 0 0 0-14.9-3M4 4v4h4", 2.3f), IconShape("M4 13a8 8 0 0 0 14.9 3M20 20v-4h-4", 2.3f)),
    "close" to listOf(IconShape("M6 6l12 12M18 6 6 18", 2.4f)),
    "minus" to listOf(IconShape("M5 12h14", 3.0f)),
    "chevron-down" to listOf(IconShape("m6 9 6 6 6-6", 2.4f)),
    "copy" to listOf(IconShape("M11.5 9.0h7.0a2.5 2.5 0 0 1 2.5 2.5v7.0a2.5 2.5 0 0 1 -2.5 2.5h-7.0a2.5 2.5 0 0 1 -2.5 -2.5v-7.0a2.5 2.5 0 0 1 2.5 -2.5z", 2.3f), IconShape("M5 15V5.5A2.5 2.5 0 0 1 7.5 3H15", 2.3f)),
)

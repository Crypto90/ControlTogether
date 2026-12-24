// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.pm.ServiceInfo
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** What the service behind other apps says it uses (HostingService): the microphone only while one talks, and never at the price of the rest. */
class SharingKindsTest {
    private val device = ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
    private val screen = ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION
    private val microphone = ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE

    @Test
    fun theMicrophoneOnlyWhileTheHostTalks() {
        assertEquals(device or microphone, sharingKinds(34, device, true).first())
        assertEquals(screen or microphone, sharingKinds(30, screen, true).first())
        assertEquals(listOf(device), sharingKinds(34, device, false))
        assertTrue(sharingKinds(35, screen or device, false).none { it and microphone != 0 })
    }

    @Test
    fun refusedTheSharingGoesOn() {
        // Android 14, behind another app: the same without the microphone
        assertEquals(listOf(device or microphone, device), sharingKinds(34, device, true))
        // This device's screen keeps its own kind before anything else is tried
        assertEquals(screen, sharingKinds(34, screen, true)[1])
        // Another app's sound was stopped, its projection is over: the console's sharing, and the voice with it
        assertEquals(listOf(screen or device or microphone, screen or device, device or microphone, device), sharingKinds(34, screen or device, true))
    }

    @Test
    fun playingIsSoundAndTheMicrophoneOnlyWhileOneIsHeard() {
        val sound = ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK
        assertEquals(sound, sharingKinds(35, sound, false).first())
        assertTrue(sharingKinds(35, sound, false).none { it and microphone != 0 })
        assertEquals(listOf(sound or microphone, sound), sharingKinds(34, sound, true).take(2))
        assertEquals(listOf(sound), sharingKinds(29, sound, true))
    }

    @Test
    fun whatGoesOnAndWhatIsOver() {
        assertEquals("In Nova's session", guestTitle(Phase.Playing, "Nova"))
        assertEquals("In a friend's session", guestTitle(Phase.Playing, ""))
        assertEquals("Joining a friend's session", guestTitle(Phase.Waiting, ""))
        assertEquals(null, guestTitle(Phase.Ended(0), "Nova"))
        assertEquals(null, guestTitle(Phase.Failed("No answer."), ""))
        assertEquals("Playing on PS5", ownTitle(false, "PS5", false))
        // A lost connection that is being got back is not over
        assertEquals("Playing on PS5", ownTitle(true, "PS5", true))
        assertEquals(null, ownTitle(true, "PS5", false))
    }

    @Test
    fun beforeAndroid11AsItWas() {
        for (sdk in 24..29) for (kinds in listOf(0, device, screen, screen or device)) assertEquals(listOf(kinds), sharingKinds(sdk, kinds, true))
    }
}

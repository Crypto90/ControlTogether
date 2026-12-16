// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import androidx.compose.runtime.MutableState
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.snapshots.Snapshot
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Test
import kotlin.concurrent.thread

/**
 * LiveStream's states are made by whichever thread touches LiveStream first. When this device hosts,
 * that can be hosting's own thread (HostShare.onState, LiveStream.hostState) while the hosting screen
 * is composed. The screen's LiveBadge then read LiveStream.state in a composition that began before
 * and stopped the app ("Reading a state that was created after the snapshot was taken", the emulator,
 * 2026-12-15). Here a snapshot taken first stands for that composition.
 */
class LiveStreamStateTest {
    /** The trap itself: if this fails, Compose reads such states now and liveState() is no longer needed. */
    @Test
    fun aStateMadeOnAnotherThreadCannotBeReadInACompositionThatBeganBefore() {
        val composing = Snapshot.takeMutableSnapshot()
        try {
            var made: MutableState<String>? = null
            thread { made = mutableStateOf("off") }.join()
            composing.enter {
                assertThrows(IllegalStateException::class.java) { made!!.value }
            }
        } finally {
            composing.dispose()
        }
    }

    @Test
    fun liveStreamFirstTouchedByHostingsThreadIsReadInACompositionThatBeganBefore() {
        val composing = Snapshot.takeMutableSnapshot()
        try {
            thread { LiveStream.live }.join() // as HostShare.onState does with hostState
            composing.enter {
                assertEquals("off", LiveStream.state)
                assertFalse(LiveStream.live)
                LiveStream.stats
                assertEquals("", LiveStream.problem)
                assertEquals("game", LiveStream.sceneShown)
                assertEquals("game", LiveStream.sceneChosen)
                LiveStream.alerts
                assertNull(LiveStream.settingsPage)
                assertNull(LiveStream.stage)
                assertFalse(LiveStream.talkOnly)
                assertFalse(LiveStream.settingsEmbedded)
            }
        } finally {
            composing.dispose()
        }
    }
}

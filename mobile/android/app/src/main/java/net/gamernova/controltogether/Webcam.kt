// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.graphics.Bitmap
import android.graphics.Matrix
import android.os.SystemClock
import androidx.activity.ComponentActivity
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.core.content.ContextCompat
import java.io.ByteArrayOutputStream
import java.util.concurrent.Executors

/**
 * Our webcam for the others: eight small pictures a second (JPEG), as the desktop app's webcam
 * sends them. `facing` "front" (else the back one when there is none) or "back"; `size` the
 * settings' Picture size, 16:9 as the desktop's: 0 Small 320 × 180, 1 Medium 480 × 270, 2 Large
 * 640 × 360 (upright on a phone held upright); -1 as it comes, 320 pixels on its longer side.
 */
class Webcam(
    private val activity: ComponentActivity,
    private val facing: String = "front",
    private val size: Int = -1,
    private val out: (ByteArray) -> Unit,
) {
    private var provider: ProcessCameraProvider? = null
    private val worker = Executors.newSingleThreadExecutor()
    @Volatile private var last = 0L
    @Volatile private var stopped = false

    fun start() {
        stopped = false
        val future = ProcessCameraProvider.getInstance(activity)
        future.addListener({
            val p = runCatching { future.get() }.getOrNull() ?: return@addListener
            if (stopped) return@addListener
            provider = p
            val wide = when (size) { 2 -> 640; 1 -> 480; 0 -> 320; else -> 0 }
            val analysis = ImageAnalysis.Builder()
                .setResolutionSelector(ResolutionSelector.Builder()
                    .setResolutionStrategy(ResolutionStrategy(android.util.Size(640, 480), ResolutionStrategy.FALLBACK_RULE_CLOSEST_LOWER_THEN_HIGHER))
                    .build())
                .setOutputImageFormat(ImageAnalysis.OUTPUT_IMAGE_FORMAT_RGBA_8888)
                .setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST)
                .build()
            analysis.setAnalyzer(worker) { image ->
                val now = SystemClock.uptimeMillis()
                if (now - last >= 125) {
                    last = now
                    runCatching {
                        val frame = image.toBitmap()
                        val rotation = image.imageInfo.rotationDegrees
                        val small = if (wide > 0) sized(frame, rotation, wide) else {
                            val m = Matrix().apply {
                                postRotate(rotation.toFloat())
                                val scale = 320f / maxOf(frame.width, frame.height)
                                postScale(scale, scale)
                            }
                            Bitmap.createBitmap(frame, 0, 0, frame.width, frame.height, m, true)
                        }
                        val jpeg = ByteArrayOutputStream()
                        small.compress(Bitmap.CompressFormat.JPEG, 70, jpeg)
                        out(jpeg.toByteArray())
                    }
                }
                image.close()
            }
            val front = CameraSelector.DEFAULT_FRONT_CAMERA
            val back = CameraSelector.DEFAULT_BACK_CAMERA
            fun has(s: CameraSelector) = runCatching { p.hasCamera(s) }.getOrDefault(false)
            val selector = if (facing == "back") { if (has(back)) back else front } else { if (has(front)) front else back }
            runCatching {
                p.unbindAll()
                p.bindToLifecycle(activity, selector, analysis)
            }
        }, ContextCompat.getMainExecutor(activity))
    }

    /** The middle 16:9 (9:16 when the picture stands upright), `wide` pixels on its longer side. */
    private fun sized(frame: Bitmap, rotation: Int, wide: Int): Bitmap {
        // In the frame as it comes (before turning): the longer side and the shorter one of the cut
        val longer = maxOf(frame.width, frame.height)
        val shorter = minOf(frame.width, frame.height)
        var cutLong = longer
        var cutShort = longer * 9 / 16
        if (cutShort > shorter) {
            cutShort = shorter
            cutLong = shorter * 16 / 9
        }
        val landscape = frame.width >= frame.height
        val w = if (landscape) cutLong else cutShort
        val h = if (landscape) cutShort else cutLong
        val m = Matrix().apply {
            postRotate(rotation.toFloat())
            val scale = wide.toFloat() / cutLong
            postScale(scale, scale)
        }
        return Bitmap.createBitmap(frame, (frame.width - w) / 2, (frame.height - h) / 2, w, h, m, true)
    }

    fun stop() {
        stopped = true
        provider?.unbindAll()
    }
}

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
 * Our webcam for the others: the front camera (else the back one), eight small pictures a second
 * (320 pixels wide, JPEG), as the desktop app's webcam sends them.
 */
class Webcam(private val activity: ComponentActivity, private val out: (ByteArray) -> Unit) {
    private var provider: ProcessCameraProvider? = null
    private val worker = Executors.newSingleThreadExecutor()
    @Volatile private var last = 0L

    fun start() {
        val future = ProcessCameraProvider.getInstance(activity)
        future.addListener({
            val p = runCatching { future.get() }.getOrNull() ?: return@addListener
            provider = p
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
                        val m = Matrix().apply {
                            postRotate(image.imageInfo.rotationDegrees.toFloat())
                            val scale = 320f / maxOf(frame.width, frame.height)
                            postScale(scale, scale)
                        }
                        val small = Bitmap.createBitmap(frame, 0, 0, frame.width, frame.height, m, true)
                        val jpeg = ByteArrayOutputStream()
                        small.compress(Bitmap.CompressFormat.JPEG, 70, jpeg)
                        out(jpeg.toByteArray())
                    }
                }
                image.close()
            }
            val selector = if (p.hasCamera(CameraSelector.DEFAULT_FRONT_CAMERA)) CameraSelector.DEFAULT_FRONT_CAMERA else CameraSelector.DEFAULT_BACK_CAMERA
            runCatching {
                p.unbindAll()
                p.bindToLifecycle(activity, selector, analysis)
            }
        }, ContextCompat.getMainExecutor(activity))
    }

    fun stop() {
        provider?.unbindAll()
    }
}

package com.dukered.webcam

import android.annotation.SuppressLint
import android.content.Context
import android.hardware.camera2.CameraCaptureSession
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraDevice
import android.hardware.camera2.CameraManager
import android.hardware.camera2.CaptureRequest
import android.os.Handler
import android.os.HandlerThread
import android.util.Range
import android.view.Surface
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/** A video source feeding an [H264Encoder]; owned by [StreamService]. */
interface Streamer {
    fun start()
    fun stop()
    fun requestKeyFrame()
    /** Stop capturing (no frames, minimal power) but keep what is cheap to keep, so [resume] is fast. */
    fun pause()
    fun resume()
    /** On-phone preview surface, or null; sources without a preview ignore it. */
    fun setPreview(s: Surface?)
    /** Mirror the front camera in the on-phone preview (selfie view); other sources ignore it. */
    fun setPreviewMirror(on: Boolean) {}
    /** "Light": the torch of a back camera (the front camera's white screen is the activity's job); others ignore it. */
    fun setLight(on: Boolean) {}
    /**
     * The monitor's second (half-size) encoder: the source starts [enc] and feeds it as well; null = stop feeding and stop it.
     * Returns false (and leaves [enc] stopped) if the source cannot do it. The source stops it on its own [stop].
     */
    fun setCompressed(enc: H264Encoder?): Boolean = false
}

/**
 * Camera2 → [GlPipeline] (upright + fitted into the canvas) → encoder input surface. The phone position comes
 * from [OrientationEventListener]. The camera session never changes while streaming: the preview is attached
 * to the GL side. [capW]×[capH] is the camera mode, the encoder size is the canvas.
 */
class CameraStreamer(
    private val ctx: Context,
    private val cameraId: String,
    private val capW: Int,
    private val capH: Int,
    private val enc: H264Encoder,
    private val onStatus: (String) -> Unit,
) : Streamer {
    private val camThread = HandlerThread("wc-camera").apply { start() }
    private val handler = Handler(camThread.looper)
    private var device: CameraDevice? = null
    private var session: CameraCaptureSession? = null
    private var gl: GlPipeline? = null
    private var camSurface: Surface? = null
    @Volatile private var running = false
    @Volatile private var light = false
    private var flash = false
    private var small: H264Encoder? = null

    override fun start() {
        val ch = (ctx.getSystemService(Context.CAMERA_SERVICE) as CameraManager).getCameraCharacteristics(cameraId)
        flash = ch.get(CameraCharacteristics.FLASH_INFO_AVAILABLE) == true
        enc.start()
        val g = GlPipeline(
            enc.input, capW, capH, enc.width, enc.height,
            ch.get(CameraCharacteristics.SENSOR_ORIENTATION) ?: 0,
            ch.get(CameraCharacteristics.LENS_FACING) == CameraCharacteristics.LENS_FACING_FRONT,
            ch.get(CameraCharacteristics.SENSOR_INFO_TIMESTAMP_SOURCE) == CameraCharacteristics.SENSOR_INFO_TIMESTAMP_SOURCE_REALTIME,
        )
        gl = g
        camSurface = g.start()
        running = true
        openCamera()
    }

    override fun setPreviewMirror(on: Boolean) { gl?.previewMirror = on }

    override fun setLight(on: Boolean) {
        light = on
        handler.post { val d = device; val s = session; val t = camSurface; if (d != null && s != null && t != null) repeat(d, s, t) }
    }

    /** (Re)starts the repeating request; the torch is part of it. */
    private fun repeat(d: CameraDevice, s: CameraCaptureSession, target: Surface) {
        try {
            val req = d.createCaptureRequest(CameraDevice.TEMPLATE_RECORD).apply {
                addTarget(target)
                set(CaptureRequest.CONTROL_AE_TARGET_FPS_RANGE, Range(enc.fps, enc.fps))
                // Electronic stabilization holds frames back: off. Optical (OIS) costs nothing, left as is.
                set(CaptureRequest.CONTROL_VIDEO_STABILIZATION_MODE, CaptureRequest.CONTROL_VIDEO_STABILIZATION_MODE_OFF)
                if (flash && light) set(CaptureRequest.FLASH_MODE, CaptureRequest.FLASH_MODE_TORCH)
            }
            s.setRepeatingRequest(req.build(), null, handler)
        } catch (_: Exception) {}
    }

    override fun requestKeyFrame() = enc.requestKeyFrame()

    override fun setCompressed(enc: H264Encoder?): Boolean {
        val g = gl ?: return false
        if (enc != null) {
            enc.start()
            g.setSmall(enc.input, enc.width, enc.height)
            if (!g.smallOk) { enc.stop(); return false }
            small = enc
        } else {
            g.setSmall(null, 0, 0)
            small?.stop(); small = null
        }
        return true
    }

    /**
     * Pause: only the capture session is closed. The camera device stays open (idle, the sensor is off): EMUI freezes
     * the process of a background app that holds no camera, and a frozen app cannot accept the next client.
     */
    override fun pause() {
        val done = CountDownLatch(1)
        handler.post {
            try { session?.close() } catch (_: Exception) {}
            session = null
            done.countDown()
        }
        done.await(2, TimeUnit.SECONDS)
    }

    override fun resume() {
        handler.post { device?.let { createSession(it) } }
        enc.requestKeyFrame()
    }

    /** Attach or detach the on-phone preview (detaching blocks until the GL side let go of the surface). */
    override fun setPreview(s: Surface?) { gl?.setPreview(s) }

    override fun stop() {
        running = false
        val closed = CountDownLatch(1)
        handler.post {
            try { session?.close() } catch (_: Exception) {}
            try { device?.close() } catch (_: Exception) {}
            closed.countDown()
        }
        closed.await(2, TimeUnit.SECONDS)
        small?.let { gl?.setSmall(null, 0, 0); it.stop() }; small = null
        gl?.stop()
        enc.stop()
        camThread.quitSafely()
    }

    @SuppressLint("MissingPermission")  // checked by StreamService before starting
    private fun openCamera() {
        val cm = ctx.getSystemService(Context.CAMERA_SERVICE) as CameraManager
        cm.openCamera(cameraId, object : CameraDevice.StateCallback() {
            override fun onOpened(d: CameraDevice) {
                if (!running) { d.close(); return }
                device = d
                createSession(d)
            }
            override fun onDisconnected(d: CameraDevice) { d.close(); device = null; onStatus("Камеру забрало другое приложение") }
            override fun onError(d: CameraDevice, error: Int) { d.close(); device = null; onStatus("Ошибка камеры $error") }
        }, handler)
    }

    /** Runs on the camera thread. */
    @Suppress("DEPRECATION")  // createCaptureSession(List) is fine on API 29+, the newer form adds nothing here
    private fun createSession(d: CameraDevice) {
        val target = camSurface ?: return
        try {
            d.createCaptureSession(listOf(target), object : CameraCaptureSession.StateCallback() {
                override fun onConfigured(s: CameraCaptureSession) {
                    if (!running) { s.close(); return }
                    session = s
                    repeat(d, s, target)
                }
                override fun onConfigureFailed(s: CameraCaptureSession) {
                    onStatus("Камера не приняла режим ${capW}×${capH}")
                }
            }, handler)
        } catch (e: Exception) {
            onStatus("Ошибка камеры: ${e.message}")
        }
    }
}

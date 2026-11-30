package com.dukered.webcam

import android.annotation.SuppressLint
import android.content.Context
import android.hardware.camera2.CameraCaptureSession
import android.hardware.camera2.CameraConstrainedHighSpeedCaptureSession
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraDevice
import android.hardware.camera2.CameraManager
import android.hardware.camera2.CaptureRequest
import android.os.Handler
import android.os.HandlerThread
import android.util.Range
import android.util.Size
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
     * Focus and exposure from the on-phone sliders: [afAuto] - continuous autofocus, else the fixed focus [focus] (0..100,
     * 0 nearest, 100 infinity); [aeAuto] - auto exposure, else the fixed one [exposure] (0..100, 0 shortest, 100 longest).
     */
    fun setManual(afAuto: Boolean, focus: Int, aeAuto: Boolean, exposure: Int) {}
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
    @Volatile private var afAuto = true
    @Volatile private var focusPos = 50
    @Volatile private var aeAuto = true
    @Volatile private var expPos = 50
    private var minFocus = 0f                                    // diopters of the nearest focus; 0 - fixed-focus lens
    private var expRange: Range<Long>? = null                    // exposure time range, ns (null - no manual sensor control)
    private var isoRange: Range<Int>? = null
    private var small: H264Encoder? = null
    /**
     * Camera frame rate in a constrained high-speed session (0 = a normal session at enc.fps). Used when the normal
     * ranges cannot give enc.fps (P30 Pro: 30 at most) but a fixed high-speed range can (120): the camera runs at 120,
     * GL sends every n-th frame to the encoder. A frame period of 8 ms instead of 33 shortens the camera's own queue.
     */
    @Volatile private var hsFps = 0

    override fun start() {
        val ch = (ctx.getSystemService(Context.CAMERA_SERVICE) as CameraManager).getCameraCharacteristics(cameraId)
        flash = ch.get(CameraCharacteristics.FLASH_INFO_AVAILABLE) == true
        minFocus = ch.get(CameraCharacteristics.LENS_INFO_MINIMUM_FOCUS_DISTANCE) ?: 0f
        val caps = ch.get(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES)
        if (caps != null && CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES_MANUAL_SENSOR in caps) {
            expRange = ch.get(CameraCharacteristics.SENSOR_INFO_EXPOSURE_TIME_RANGE)
            isoRange = ch.get(CameraCharacteristics.SENSOR_INFO_SENSITIVITY_RANGE)
        }
        hsFps = highSpeedFps(ch, capW, capH, enc.fps)
        android.util.Log.i("WebCam", "camera $cameraId ${capW}x$capH stream ${enc.fps} fps, high-speed $hsFps")
        enc.start()
        val g = GlPipeline(
            enc.input, capW, capH, enc.width, enc.height,
            ch.get(CameraCharacteristics.SENSOR_ORIENTATION) ?: 0,
            ch.get(CameraCharacteristics.LENS_FACING) == CameraCharacteristics.LENS_FACING_FRONT,
            ch.get(CameraCharacteristics.SENSOR_INFO_TIMESTAMP_SOURCE) == CameraCharacteristics.SENSOR_INFO_TIMESTAMP_SOURCE_REALTIME,
        )
        if (hsFps > 0) g.minFrameNs = 750_000_000L / enc.fps   // 3/4 of the stream period: 120 -> 60 keeps every 2nd frame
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

    override fun setManual(afAuto: Boolean, focus: Int, aeAuto: Boolean, exposure: Int) {
        this.afAuto = afAuto; focusPos = focus; this.aeAuto = aeAuto; expPos = exposure
        handler.post { val d = device; val s = session; val t = camSurface; if (d != null && s != null && t != null) repeat(d, s, t) }
    }

    /**
     * (Re)starts the repeating request; the torch is part of it. TEMPLATE_PREVIEW, not RECORD: the record template asks
     * for quality processing and deeper buffering; fast noise reduction and edges cost the least time per frame.
     */
    private fun repeat(d: CameraDevice, s: CameraCaptureSession, target: Surface) {
        try {
            val hs = s is CameraConstrainedHighSpeedCaptureSession
            val fps = if (hs) hsFps else enc.fps
            val req = d.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW).apply {
                addTarget(target)
                set(CaptureRequest.CONTROL_AE_TARGET_FPS_RANGE, Range(fps, fps))
                // Electronic stabilization holds frames back: off. Optical (OIS) costs nothing, left as is.
                set(CaptureRequest.CONTROL_VIDEO_STABILIZATION_MODE, CaptureRequest.CONTROL_VIDEO_STABILIZATION_MODE_OFF)
                if (!hs) {
                    set(CaptureRequest.NOISE_REDUCTION_MODE, CaptureRequest.NOISE_REDUCTION_MODE_FAST)
                    set(CaptureRequest.EDGE_MODE, CaptureRequest.EDGE_MODE_FAST)
                }
                if (flash && light) set(CaptureRequest.FLASH_MODE, CaptureRequest.FLASH_MODE_TORCH)
                // Focus: auto = continuous video AF; fixed = AF off and the lens at the slider's distance (diopters, 0 = infinity).
                if (minFocus > 0f) {
                    if (afAuto) set(CaptureRequest.CONTROL_AF_MODE, CaptureRequest.CONTROL_AF_MODE_CONTINUOUS_VIDEO)
                    else {
                        set(CaptureRequest.CONTROL_AF_MODE, CaptureRequest.CONTROL_AF_MODE_OFF)
                        set(CaptureRequest.LENS_FOCUS_DISTANCE, minFocus * (1f - focusPos / 100f))
                    }
                }
                // Exposure: fixed = AE off, time from the slider (log scale, up to one frame period), ISO fixed at about 400.
                val er = expRange; val ir = isoRange
                if (!aeAuto && er != null && ir != null) {
                    val frame = 1_000_000_000L / fps
                    val lo = maxOf(er.lower, 50_000L); val hi = maxOf(minOf(er.upper, frame), lo)
                    val t = (lo * Math.pow(hi.toDouble() / lo, expPos / 100.0)).toLong().coerceIn(lo, hi)
                    set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_OFF)
                    set(CaptureRequest.SENSOR_EXPOSURE_TIME, t)
                    set(CaptureRequest.SENSOR_SENSITIVITY, 400.coerceIn(ir.lower, ir.upper))
                    set(CaptureRequest.SENSOR_FRAME_DURATION, maxOf(frame, t))
                }
            }
            if (s is CameraConstrainedHighSpeedCaptureSession) s.setRepeatingBurst(s.createHighSpeedRequestList(req.build()), null, handler)
            else s.setRepeatingRequest(req.build(), null, handler)
        } catch (e: Exception) {
            android.util.Log.w("WebCam", "repeating request failed", e)
        }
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
        val cb = object : CameraCaptureSession.StateCallback() {
            override fun onConfigured(s: CameraCaptureSession) {
                if (!running) { s.close(); return }
                session = s
                repeat(d, s, target)
            }
            override fun onConfigureFailed(s: CameraCaptureSession) {
                if (hsFps > 0) {
                    // No high-speed session after all: the normal one (its own frame rate, no frame skipping).
                    android.util.Log.w("WebCam", "high-speed session failed, normal session")
                    noHighSpeed()
                    handler.post { if (running) createSession(d) }
                } else onStatus("Камера не приняла режим ${capW}×${capH}")
            }
        }
        try {
            if (hsFps > 0) d.createConstrainedHighSpeedCaptureSession(listOf(target), cb, handler)
            else d.createCaptureSession(listOf(target), cb, handler)
        } catch (e: Exception) {
            if (hsFps > 0) {
                android.util.Log.w("WebCam", "high-speed session refused, normal session", e)
                noHighSpeed(); createSession(d); return
            }
            onStatus("Ошибка камеры: ${e.message}")
        }
    }

    private fun noHighSpeed() { hsFps = 0; gl?.minFrameNs = 0 }

    companion object {
        /**
         * The fixed high-speed rate the camera needs for [fps] at [w]x[h] in a constrained high-speed session, or 0 when
         * a normal session gives [fps] (or nothing can). The rate is a multiple of [fps], so skipping frames stays even.
         */
        fun highSpeedFps(ch: CameraCharacteristics, w: Int, h: Int, fps: Int): Int {
            val normal = ch.get(CameraCharacteristics.CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES).orEmpty()
            if (fps <= 0 || normal.any { it.lower == fps && it.upper == fps }) return 0
            val caps = ch.get(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES) ?: return 0
            if (CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES_CONSTRAINED_HIGH_SPEED_VIDEO !in caps) return 0
            val map = ch.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP) ?: return 0
            val size = Size(w, h)
            if (size !in map.highSpeedVideoSizes) return 0
            return map.getHighSpeedVideoFpsRangesFor(size)
                .filter { it.lower == it.upper && it.upper >= fps && it.upper % fps == 0 }
                .minOfOrNull { it.upper } ?: 0
        }
    }
}

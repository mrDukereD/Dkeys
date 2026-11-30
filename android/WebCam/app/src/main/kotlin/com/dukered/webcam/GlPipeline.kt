package com.dukered.webcam

import android.graphics.SurfaceTexture
import android.opengl.EGL14
import android.opengl.EGLConfig
import android.opengl.EGLContext
import android.opengl.EGLDisplay
import android.opengl.EGLExt
import android.opengl.EGLSurface
import android.opengl.GLES11Ext
import android.opengl.GLES20
import android.opengl.Matrix
import android.os.Handler
import android.os.HandlerThread
import android.os.SystemClock
import android.view.Surface
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/**
 * Camera → OES texture → EGL → encoder input surface (and the optional on-phone preview surface).
 * Turns the picture upright for the current phone position and fits it into the canvas with black bars
 * (no crop, no stretch). No queues: a frame is drawn on the GL thread straight from onFrameAvailable,
 * with the camera's own timestamp as the presentation time (so the encoder status "камера→кодер" keeps working).
 *
 * [srcW]×[srcH] — camera buffer size (sensor orientation), [sensorOrientation] — CameraCharacteristics.SENSOR_ORIENTATION.
 */
class GlPipeline(
    private val encoderSurface: Surface,
    private val srcW: Int,
    private val srcH: Int,
    private val canvasW: Int,
    private val canvasH: Int,
    private val sensorOrientation: Int,
    private val front: Boolean,
    /** Camera timestamps are CLOCK_BOOTTIME (SENSOR_INFO_TIMESTAMP_SOURCE_REALTIME) instead of System.nanoTime's base. */
    private val realtimeClock: Boolean,
) {
    private val thread = HandlerThread("wc-gl").apply { start() }
    private val handler = Handler(thread.looper)

    private var dpy: EGLDisplay = EGL14.EGL_NO_DISPLAY
    private var ctx: EGLContext = EGL14.EGL_NO_CONTEXT
    private var cfg: EGLConfig? = null
    private var encSurf: EGLSurface = EGL14.EGL_NO_SURFACE
    private var prevSurf: EGLSurface = EGL14.EGL_NO_SURFACE
    private var smallSurf: EGLSurface = EGL14.EGL_NO_SURFACE
    private var smallW = 0
    private var smallH = 0
    private var program = 0
    private var aPos = 0
    private var uMvp = 0
    private var uTexM = 0
    private var tex = 0
    private var st: SurfaceTexture? = null
    private var camSurface: Surface? = null
    private var released = false

    private val texM = FloatArray(16)
    private val mvp = FloatArray(16)
    private val quad = ByteBuffer.allocateDirect(8 * 4).order(ByteOrder.nativeOrder()).asFloatBuffer().apply {
        put(floatArrayOf(-0.5f, -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f)); position(0)
    }
    private var logged = false

    /**
     * Frame skipping for a camera faster than the stream (high-speed 120 -> 60): a frame closer than this to the last
     * drawn one is consumed but not drawn. 0 = draw every frame.
     */
    @Volatile var minFrameNs = 0L
    private var lastDrawTs = Long.MIN_VALUE

    /** On-phone preview of the front camera: mirrored like a selfie viewfinder (the stream is never mirrored). */
    @Volatile var previewMirror = true

    /**
     * The stream does not depend on how the phone is held: the canvas orientation (chosen by the PC) decides. A horizontal
     * canvas is the phone held landscape (top to the left, position 270), a vertical canvas is the phone held portrait (0).
     */
    private val streamRotation = if (canvasW >= canvasH) 270 else 0

    /** Creates the GL side; returns the surface for the camera. */
    fun start(): Surface {
        val done = CountDownLatch(1)
        var err: Throwable? = null
        handler.post {
            try { init() } catch (t: Throwable) { err = t }
            done.countDown()
        }
        if (!done.await(5, TimeUnit.SECONDS)) throw IllegalStateException("GL не запустился")
        err?.let { throw IllegalStateException("GL: ${it.message}", it) }
        return camSurface!!
    }

    /**
     * Attach or detach the on-phone preview. Detaching (null) blocks until the EGL surface is gone,
     * so the caller may release the Surface right after.
     */
    fun setPreview(s: Surface?) {
        val done = CountDownLatch(1)
        handler.post {
            if (!released) {
                destroyPreview()
                if (s != null && s.isValid) {
                    try {
                        prevSurf = EGL14.eglCreateWindowSurface(dpy, cfg, s, intArrayOf(EGL14.EGL_NONE), 0)
                        if (prevSurf == EGL14.EGL_NO_SURFACE) android.util.Log.w("WebCam", "preview: no EGL surface")
                    } catch (e: Exception) {
                        prevSurf = EGL14.EGL_NO_SURFACE
                    }
                }
            }
            done.countDown()
        }
        if (s == null) done.await(2, TimeUnit.SECONDS)
    }

    /**
     * Attach or detach the second encoder surface (the monitor's half-size stream): same picture, same rotation, no mirror,
     * its own presentation time. Blocks until done, so the caller may stop that encoder right after detaching.
     */
    fun setSmall(s: Surface?, w: Int, h: Int) {
        val done = CountDownLatch(1)
        handler.post {
            if (!released) {
                destroySmall()
                if (s != null && s.isValid) {
                    try {
                        smallSurf = EGL14.eglCreateWindowSurface(dpy, cfg, s, intArrayOf(EGL14.EGL_NONE), 0)
                        smallW = w; smallH = h
                        smallOk = smallSurf != EGL14.EGL_NO_SURFACE
                        if (smallSurf == EGL14.EGL_NO_SURFACE) android.util.Log.w("WebCam", "small: no EGL surface")
                    } catch (e: Exception) {
                        smallSurf = EGL14.EGL_NO_SURFACE
                    }
                }
            }
            done.countDown()
        }
        done.await(2, TimeUnit.SECONDS)
    }

    /** True while the second surface exists (checked after [setSmall]). */
    @Volatile var smallOk = false
        private set

    fun stop() {
        val done = CountDownLatch(1)
        handler.post {
            released = true
            try {
                st?.setOnFrameAvailableListener(null)
                destroyPreview()
                destroySmall()
                if (dpy != EGL14.EGL_NO_DISPLAY) {
                    EGL14.eglMakeCurrent(dpy, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT)
                    if (encSurf != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(dpy, encSurf)
                    if (ctx != EGL14.EGL_NO_CONTEXT) EGL14.eglDestroyContext(dpy, ctx)
                    EGL14.eglTerminate(dpy)
                }
                camSurface?.release()
                st?.release()
            } catch (_: Exception) {}
            done.countDown()
        }
        done.await(2, TimeUnit.SECONDS)
        thread.quitSafely()
    }

    // ---- GL thread ----

    private fun init() {
        dpy = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY)
        val v = IntArray(2)
        if (!EGL14.eglInitialize(dpy, v, 0, v, 1)) throw IllegalStateException("eglInitialize")
        val attribs = intArrayOf(
            EGL14.EGL_RENDERABLE_TYPE, EGL14.EGL_OPENGL_ES2_BIT,
            EGL14.EGL_RED_SIZE, 8, EGL14.EGL_GREEN_SIZE, 8, EGL14.EGL_BLUE_SIZE, 8, EGL14.EGL_ALPHA_SIZE, 8,
            EGL_RECORDABLE_ANDROID, 1,
            EGL14.EGL_NONE,
        )
        val cfgs = arrayOfNulls<EGLConfig>(1)
        val n = IntArray(1)
        if (!EGL14.eglChooseConfig(dpy, attribs, 0, cfgs, 0, 1, n, 0) || n[0] == 0) throw IllegalStateException("eglChooseConfig")
        cfg = cfgs[0]
        ctx = EGL14.eglCreateContext(dpy, cfg, EGL14.EGL_NO_CONTEXT, intArrayOf(EGL14.EGL_CONTEXT_CLIENT_VERSION, 2, EGL14.EGL_NONE), 0)
        encSurf = EGL14.eglCreateWindowSurface(dpy, cfg, encoderSurface, intArrayOf(EGL14.EGL_NONE), 0)
        if (encSurf == EGL14.EGL_NO_SURFACE) throw IllegalStateException("eglCreateWindowSurface")
        EGL14.eglMakeCurrent(dpy, encSurf, encSurf, ctx)
        EGL14.eglSwapInterval(dpy, 0)

        program = link(VERTEX, FRAGMENT)
        aPos = GLES20.glGetAttribLocation(program, "aPos")
        uMvp = GLES20.glGetUniformLocation(program, "uMvp")
        uTexM = GLES20.glGetUniformLocation(program, "uTexM")
        val t = IntArray(1)
        GLES20.glGenTextures(1, t, 0)
        tex = t[0]
        GLES20.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, tex)
        GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_MIN_FILTER, GLES20.GL_LINEAR)
        GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_MAG_FILTER, GLES20.GL_LINEAR)
        GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_WRAP_S, GLES20.GL_CLAMP_TO_EDGE)
        GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_WRAP_T, GLES20.GL_CLAMP_TO_EDGE)

        val s = SurfaceTexture(tex)
        s.setDefaultBufferSize(srcW, srcH)
        s.setOnFrameAvailableListener({ drawFrame() }, handler)
        st = s
        camSurface = Surface(s)
    }

    private fun drawFrame() {
        if (released) return
        val s = st ?: return
        try {
            EGL14.eglMakeCurrent(dpy, encSurf, encSurf, ctx)
            s.updateTexImage()
            s.getTransformMatrix(texM)
            var ts = s.timestamp
            if (realtimeClock) ts -= SystemClock.elapsedRealtimeNanos() - System.nanoTime()
            val skip = minFrameNs
            if (skip > 0 && lastDrawTs != Long.MIN_VALUE && ts - lastDrawTs in 0 until skip) return
            lastDrawTs = ts
            render(canvasW, canvasH, streamRotation, true, false)
            EGLExt.eglPresentationTimeANDROID(dpy, encSurf, ts)
            EGL14.eglSwapBuffers(dpy, encSurf)

            if (smallSurf != EGL14.EGL_NO_SURFACE) {
                EGL14.eglMakeCurrent(dpy, smallSurf, smallSurf, ctx)
                render(smallW, smallH, streamRotation, true, false)
                EGLExt.eglPresentationTimeANDROID(dpy, smallSurf, ts)
                if (!EGL14.eglSwapBuffers(dpy, smallSurf)) destroySmall()
            }

            if (prevSurf != EGL14.EGL_NO_SURFACE) {
                EGL14.eglMakeCurrent(dpy, prevSurf, prevSurf, ctx)
                val sz = IntArray(1)
                EGL14.eglQuerySurface(dpy, prevSurf, EGL14.EGL_WIDTH, sz, 0)
                val pw = sz[0]
                EGL14.eglQuerySurface(dpy, prevSurf, EGL14.EGL_HEIGHT, sz, 0)
                render(pw, sz[0], 0, false, previewMirror)
                if (!EGL14.eglSwapBuffers(dpy, prevSurf)) destroyPreview()
            }
        } catch (e: Exception) {
            android.util.Log.w("WebCam", "draw failed", e)
        }
    }

    /**
     * Draw the camera texture upright for the phone position [dev] into a vw×vh viewport.
     * [stream] = true (the encoder canvas): the picture FILLS the canvas, extra is cropped, front camera unmirrored — the canvas
     * orientation is chosen by the PC and the picture never snaps between bars and full frame.
     * [stream] = false (the on-phone preview, dev=0, fixed): the whole picture is fitted with black bars, front camera mirrored.
     */
    private fun render(vw: Int, vh: Int, dev: Int, stream: Boolean, mirrorPreview: Boolean) {
        GLES20.glViewport(0, 0, vw, vh)
        GLES20.glClearColor(0f, 0f, 0f, 1f)
        GLES20.glClear(GLES20.GL_COLOR_BUFFER_BIT)
        if (vw <= 0 || vh <= 0) return

        // How far the texture matrix has already turned the buffer (clockwise): the direction of the quad's
        // "up" axis in texture space; the buffer's own "up" is (0,-1).
        val dx = texM[4]
        val dy = texM[5]
        val rm = when {
            dy < -0.5f -> 0
            dx < -0.5f -> 90
            dy > 0.5f -> 180
            else -> 270
        }
        // The texture matrix of a front camera carries a horizontal flip (det > 0; an unmirrored matrix, like the
        // back camera's, has det < 0). It is undone by a flip of the finished picture (after the rotation), so the
        // rotation sum stays the same for both cameras.
        val mirrored = texM[0] * texM[5] - texM[4] * texM[1] > 0f
        val total = (sensorOrientation + dev) % 360
        val extra = (total - rm + 360) % 360
        val w0 = if (rm % 180 == 0) srcW else srcH
        val h0 = if (rm % 180 == 0) srcH else srcW
        val fw = if (extra % 180 == 0) w0 else h0
        val fh = if (extra % 180 == 0) h0 else w0
        val scale = if (stream) maxOf(vw.toFloat() / fw, vh.toFloat() / fh) else minOf(vw.toFloat() / fw, vh.toFloat() / fh)

        if (!logged) {
            logged = true
            android.util.Log.i("WebCam", "GL: sensor=$sensorOrientation front=$front mirrored=$mirrored texRot=$rm extra=$extra dev=$dev texM=${texM.joinToString(",")} " +
                "src=${srcW}x$srcH canvas=${canvasW}x$canvasH realtime=$realtimeClock")
        }

        Matrix.setIdentityM(mvp, 0)
        Matrix.scaleM(mvp, 0, 2f / vw, 2f / vh, 1f)
        if (mirrored && (stream || !mirrorPreview)) Matrix.scaleM(mvp, 0, -1f, 1f, 1f)
        Matrix.scaleM(mvp, 0, scale, scale, 1f)
        Matrix.rotateM(mvp, 0, -extra.toFloat(), 0f, 0f, 1f)
        Matrix.scaleM(mvp, 0, w0.toFloat(), h0.toFloat(), 1f)

        GLES20.glUseProgram(program)
        GLES20.glActiveTexture(GLES20.GL_TEXTURE0)
        GLES20.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, tex)
        GLES20.glUniformMatrix4fv(uMvp, 1, false, mvp, 0)
        GLES20.glUniformMatrix4fv(uTexM, 1, false, texM, 0)
        GLES20.glEnableVertexAttribArray(aPos)
        GLES20.glVertexAttribPointer(aPos, 2, GLES20.GL_FLOAT, false, 8, quad)
        GLES20.glDrawArrays(GLES20.GL_TRIANGLE_STRIP, 0, 4)
        GLES20.glDisableVertexAttribArray(aPos)
    }

    private fun destroySmall() {
        if (smallSurf != EGL14.EGL_NO_SURFACE) {
            EGL14.eglMakeCurrent(dpy, encSurf, encSurf, ctx)
            EGL14.eglDestroySurface(dpy, smallSurf)
            smallSurf = EGL14.EGL_NO_SURFACE
        }
        smallOk = false
    }

    private fun destroyPreview() {
        if (prevSurf != EGL14.EGL_NO_SURFACE) {
            // The preview surface may be current: switch to the encoder surface first.
            EGL14.eglMakeCurrent(dpy, encSurf, encSurf, ctx)
            EGL14.eglDestroySurface(dpy, prevSurf)
            prevSurf = EGL14.EGL_NO_SURFACE
        }
    }

    private fun link(vs: String, fs: String): Int {
        val p = GLES20.glCreateProgram()
        GLES20.glAttachShader(p, compile(GLES20.GL_VERTEX_SHADER, vs))
        GLES20.glAttachShader(p, compile(GLES20.GL_FRAGMENT_SHADER, fs))
        GLES20.glLinkProgram(p)
        val ok = IntArray(1)
        GLES20.glGetProgramiv(p, GLES20.GL_LINK_STATUS, ok, 0)
        if (ok[0] == 0) throw IllegalStateException("link: " + GLES20.glGetProgramInfoLog(p))
        return p
    }

    private fun compile(type: Int, src: String): Int {
        val s = GLES20.glCreateShader(type)
        GLES20.glShaderSource(s, src)
        GLES20.glCompileShader(s)
        val ok = IntArray(1)
        GLES20.glGetShaderiv(s, GLES20.GL_COMPILE_STATUS, ok, 0)
        if (ok[0] == 0) throw IllegalStateException("shader: " + GLES20.glGetShaderInfoLog(s))
        return s
    }

    private companion object {
        const val EGL_RECORDABLE_ANDROID = 0x3142
        const val VERTEX = """
            uniform mat4 uMvp;
            uniform mat4 uTexM;
            attribute vec2 aPos;
            varying vec2 vTex;
            void main() {
                gl_Position = uMvp * vec4(aPos, 0.0, 1.0);
                vTex = (uTexM * vec4(aPos + 0.5, 0.0, 1.0)).xy;
            }
        """
        const val FRAGMENT = """
            #extension GL_OES_EGL_image_external : require
            precision mediump float;
            varying vec2 vTex;
            uniform samplerExternalOES uTex;
            void main() { gl_FragColor = texture2D(uTex, vTex); }
        """
    }
}

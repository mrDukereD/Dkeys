package com.dukered.webcam

import android.content.Context
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.media.projection.MediaProjection
import android.view.Surface

/**
 * Screen capture: MediaProjection mirrors the phone screen into a virtual display that draws straight
 * into the encoder input surface. The virtual display has the stream size (16:9); Android fits the screen
 * into it keeping the aspect (black bars), so a rotation of the phone needs no restart.
 * The [projection] (user's consent, single use) belongs to [StreamService]: [stop] only releases the display and the
 * encoder, so the source can sleep without a client and wake without a new consent dialog.
 */
class ScreenStreamer(
    private val ctx: Context,
    private val projection: MediaProjection,
    private val enc: H264Encoder,
) : Streamer {
    private var display: VirtualDisplay? = null
    private var smallDisplay: VirtualDisplay? = null
    private var small: H264Encoder? = null

    override fun start() {
        enc.start()
        mirror()
    }

    override fun pause() { display?.release(); display = null; smallDisplay?.release(); smallDisplay = null }

    override fun resume() { if (display == null) mirror(); small?.let { if (smallDisplay == null) mirrorSmall(it) }; enc.requestKeyFrame() }

    private fun mirror() {
        display = projection.createVirtualDisplay(
            "WebCam", enc.width, enc.height, ctx.resources.displayMetrics.densityDpi,
            DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR, enc.input, null, null,
        )
    }

    /** The monitor's half-size stream: a second virtual display straight into the second encoder (no GL on this path). */
    override fun setCompressed(enc: H264Encoder?): Boolean {
        if (enc == null) {
            smallDisplay?.release(); smallDisplay = null
            small?.stop(); small = null
            return true
        }
        return try {
            enc.start()
            small = enc
            mirrorSmall(enc)
            true
        } catch (e: Exception) {
            android.util.Log.w("WebCam", "second screen display failed", e)
            small = null
            smallDisplay?.release(); smallDisplay = null
            enc.stop()
            false
        }
    }

    private fun mirrorSmall(e: H264Encoder) {
        smallDisplay = projection.createVirtualDisplay(
            "WebCam-monitor", e.width, e.height, ctx.resources.displayMetrics.densityDpi,
            DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR, e.input, null, null,
        )
    }

    override fun stop() {
        smallDisplay?.release(); smallDisplay = null
        small?.stop(); small = null
        display?.release(); display = null
        enc.stop()
    }

    override fun requestKeyFrame() = enc.requestKeyFrame()

    override fun setPreview(s: Surface?) {}  // a preview of the screen would mirror itself
}

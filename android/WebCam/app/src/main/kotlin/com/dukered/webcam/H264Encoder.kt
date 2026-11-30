package com.dukered.webcam

import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.os.Build
import android.os.Bundle
import android.os.SystemClock
import android.view.Surface
import kotlin.concurrent.thread

/**
 * Hardware H.264 encoder with an input surface (the source draws into [input]) and a drain thread that
 * hands every frame to all [servers]. [what] names the source in the status line ("камера", "экран").
 * [repeatUs] > 0: repeat the last frame after that pause (screen capture produces no frames when idle).
 */
class H264Encoder(
    val width: Int,
    val height: Int,
    val fps: Int,
    private val bitrate: Int,
    private val servers: List<StreamServer>,
    private val what: String,
    private val repeatUs: Long,
    private val onStatus: (String) -> Unit,
    /** The half-size monitor encoder: its SPS/PPS and frames go to [StreamServer.configSmall] / `send(small = true)`, no status line. */
    private val small: Boolean = false,
) {
    private val codec = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC)
    lateinit var input: Surface
        private set
    private var drain: Thread? = null
    @Volatile private var running = false

    fun start() {
        try {
            codec.configure(format(tuned = true), null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        } catch (e: MediaCodec.CodecException) {
            // Some vendor encoders reject an optional key and fail the whole configure: retry with the basics.
            codec.reset()
            codec.configure(format(tuned = false), null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        }
        input = codec.createInputSurface()
        codec.start()
        running = true
        drain = thread(name = "wc-drain") { drainLoop() }
    }

    /** Ask for a key frame now (a new client must start from one). */
    fun requestKeyFrame() {
        if (!running) return
        try {
            codec.setParameters(Bundle().apply { putInt(MediaCodec.PARAMETER_KEY_REQUEST_SYNC_FRAME, 0) })
        } catch (_: IllegalStateException) {}
    }

    /** Call after the source stopped drawing into [input]. */
    fun stop() {
        running = false
        drain?.join(1000)
        try { codec.stop() } catch (_: Exception) {}
        codec.release()
        if (::input.isInitialized) input.release()
    }

    /** [tuned] adds the low-latency keys that are optional; without them the encoder still runs, maybe slower. */
    private fun format(tuned: Boolean): MediaFormat {
        val caps = codec.codecInfo.getCapabilitiesForType(MediaFormat.MIMETYPE_VIDEO_AVC)
        return MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, width, height).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            setInteger(MediaFormat.KEY_BIT_RATE, bitrate)
            if (caps.encoderCapabilities.isBitrateModeSupported(MediaCodecInfo.EncoderCapabilities.BITRATE_MODE_CBR))
                setInteger(MediaFormat.KEY_BITRATE_MODE, MediaCodecInfo.EncoderCapabilities.BITRATE_MODE_CBR)
            setInteger(MediaFormat.KEY_FRAME_RATE, fps)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
            if (repeatUs > 0) setLong(MediaFormat.KEY_REPEAT_PREVIOUS_FRAME_AFTER, repeatUs)
            if (!tuned) return@apply
            // No KEY_PREPEND_HEADER_TO_SYNC_FRAMES: the HiSilicon encoder (P30 Pro) fails configure with it.
            // A new client gets SPS/PPS from StreamServer instead.
            setInteger(MediaFormat.KEY_PRIORITY, 0)      // realtime
            setInteger(MediaFormat.KEY_MAX_B_FRAMES, 0)  // B-frames reorder = latency
            if (Build.VERSION.SDK_INT >= 30) setInteger(MediaFormat.KEY_LATENCY, 1)
        }
    }

    private fun drainLoop() {
        val info = MediaCodec.BufferInfo()
        val off = Protocol.PACKET_HEADER  // room for the framed packet header in front of the data
        var buf = ByteArray(1 shl 20)
        // pts = capture time in System.nanoTime() base, even when the camera reports REALTIME
        // timestamps (checked on P30 Pro): the encoder input surface converts them.
        var frames = 0
        var bytes = 0L
        var lagSum = 0L
        var lagN = 0
        var t0 = SystemClock.elapsedRealtime()
        while (running) {
            val i = try { codec.dequeueOutputBuffer(info, 100_000) } catch (_: IllegalStateException) { break }
            if (i >= 0) {
                val ob = codec.getOutputBuffer(i)
                if (ob != null && info.size > 0) {
                    if (buf.size < off + info.size) buf = ByteArray((off + info.size) * 2)
                    ob.position(info.offset)
                    ob.get(buf, off, info.size)
                    if (info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0) {
                        val c = buf.copyOfRange(off, off + info.size)
                        servers.forEach { if (small) it.configSmall = c else it.config = c }
                    } else {
                        val key = info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME != 0
                        frames++
                        val lag = System.nanoTime() / 1000 - info.presentationTimeUs
                        if (lag in 0..2_000_000) { lagSum += lag; lagN++ }
                        for (s in servers) if (s.send(buf, off, info.size, info.presentationTimeUs, key, small) && !s.isMonitor) bytes += info.size
                    }
                }
                codec.releaseOutputBuffer(i, false)
            }
            val now = SystemClock.elapsedRealtime()
            if (small) { if (now - t0 >= 1000) t0 = now }
            else if (now - t0 >= 1000) {
                val sec = (now - t0) / 1000.0
                val lagText = if (lagN > 0) " · $what→кодер ${lagSum / lagN / 1000} мс" else ""
                val mon = servers.firstOrNull { it.isMonitor }
                val monText = if (mon?.connected != true) null
                    else "Монитор подключён" + (if (mon.monitorCompressed) " (сжатый)" else if (mon.compressUnavailable) " (сжатие недоступно)" else "")
                val pcText = when {
                    servers.getOrNull(0)?.connected == true -> if (servers[0].viaWifi) "ПК подключён (Wi-Fi)" else "ПК подключён"
                    servers.getOrNull(1)?.connected == true -> "ffplay подключён"
                    else -> null
                }
                val who = listOfNotNull(pcText, monText).joinToString(" + ").ifEmpty { null }
                onStatus(
                    (if (who != null) "$who · %.0f fps · %.1f Мбит/с".format(frames / sec, bytes * 8 / sec / 1e6)
                    else "Ждёт ПК · $what %.0f fps".format(frames / sec)) + lagText
                )
                frames = 0; bytes = 0; t0 = now; lagSum = 0; lagN = 0
            }
        }
    }
}

package com.dukered.webcam

import android.Manifest
import android.annotation.TargetApi
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.graphics.drawable.Icon
import android.net.wifi.WifiManager
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.PowerManager
import android.os.SystemClock
import android.view.Surface

/**
 * Foreground service (type camera) that owns the camera, the encoder and both servers, so streaming goes on
 * with the app in the background or the screen off. Same process as the activity: it talks to it through
 * the static [instance] / [statusListener].
 */
@TargetApi(Build.VERSION_CODES.Q)  // camera and screen capture need Android 10+; Monitor mode does not use this service
class StreamService : Service() {

    data class Params(val cameraId: String, val width: Int, val height: Int, val fps: Int, val bitrate: Int, val vertical: Boolean = false)

    companion object {
        const val ACTION_STOP = "com.dukered.webcam.STOP"
        const val EXTRA_CAMERA = "camera"
        const val EXTRA_WIDTH = "width"
        const val EXTRA_HEIGHT = "height"
        const val EXTRA_FPS = "fps"
        const val EXTRA_BITRATE = "bitrate"
        const val EXTRA_VERTICAL = "vertical"
        const val EXTRA_PROJECTION = "projection"
        const val EXTRA_PROJECTION_CODE = "projectionCode"
        /** cameraId value meaning "the phone screen". */
        const val SOURCE_SCREEN = "screen"
        private const val CHANNEL = "stream"
        private const val NOTIFY_ID = 1
        /** Nobody connected for this long (and no preview open): the camera/screen and the encoder are released. */
        private const val IDLE_PAUSE_MS = 10_000L

        /** Set while streaming; only touched on the main thread. */
        var instance: StreamService? = null
            private set
        /** Called on the main thread with every status line. */
        var statusListener: ((String) -> Unit)? = null
        var lastStatus = "Остановлено"
            private set

        /** ~0.2 bit per pixel: 1080p30 ≈ 12 Mbit/s, 4K30 ≈ 50 Mbit/s — plenty of headroom over USB. */
        fun defaultBitrate(w: Int, h: Int, fps: Int) = (w.toLong() * h * fps / 5).coerceAtMost(60_000_000).toInt()

        /** [projection]/[projectionCode]: the screen-capture consent, only for [SOURCE_SCREEN]. */
        fun start(ctx: Context, p: Params, projectionCode: Int = 0, projection: Intent? = null) {
            ctx.startForegroundService(Intent(ctx, StreamService::class.java)
                .putExtra(EXTRA_CAMERA, p.cameraId).putExtra(EXTRA_WIDTH, p.width).putExtra(EXTRA_HEIGHT, p.height)
                .putExtra(EXTRA_FPS, p.fps).putExtra(EXTRA_BITRATE, p.bitrate).putExtra(EXTRA_VERTICAL, p.vertical)
                .putExtra(EXTRA_PROJECTION_CODE, projectionCode).putExtra(EXTRA_PROJECTION, projection))
        }

        fun stop(ctx: Context) {
            ctx.startService(Intent(ctx, StreamService::class.java).setAction(ACTION_STOP))
        }
    }

    private var lastStatLog = 0L
    private val main = Handler(Looper.getMainLooper())
    private var streamer: Streamer? = null
    private var servers: List<StreamServer> = emptyList()
    private var wakeLock: PowerManager.WakeLock? = null
    private var wifiLock: WifiManager.WifiLock? = null
    private var discovery: Discovery? = null
    private var monitor: StreamServer? = null
    @Volatile private var smallEnc: H264Encoder? = null
    private val smallLock = Any()
    private val smallExec = java.util.concurrent.Executors.newSingleThreadExecutor { r -> Thread(r, "wc-small").apply { isDaemon = true } }
    private var previewSurface: Surface? = null
    private var projection: MediaProjection? = null
    private var canvasW = 0
    private var canvasH = 0
    private var paused = false
    private var idleSince = 0L
    var params: Params? = null
        private set

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == ACTION_STOP) {
            stopSelf()
            return START_NOT_STICKY
        }
        val w = intent?.getIntExtra(EXTRA_WIDTH, 1920) ?: 1920
        val h = intent?.getIntExtra(EXTRA_HEIGHT, 1080) ?: 1080
        val fps = intent?.getIntExtra(EXTRA_FPS, 30) ?: 30
        val p = Params(
            intent?.getStringExtra(EXTRA_CAMERA) ?: "0", w, h, fps,
            intent?.getIntExtra(EXTRA_BITRATE, 0)?.takeIf { it > 0 } ?: defaultBitrate(w, h, fps),
            intent?.getBooleanExtra(EXTRA_VERTICAL, false) ?: false,
        )
        val screen = p.cameraId == SOURCE_SCREEN
        startForeground(NOTIFY_ID, notification(p),
            if (screen) ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION else ServiceInfo.FOREGROUND_SERVICE_TYPE_CAMERA)
        if (screen) {
            // A screen consent is single use: every start of the screen source is a new projection.
            @Suppress("DEPRECATION")
            val data = intent?.getParcelableExtra<Intent>(EXTRA_PROJECTION)
            val code = intent?.getIntExtra(EXTRA_PROJECTION_CODE, 0) ?: 0
            if (data == null) {
                postStatus("Для экрана нужно подтверждение на телефоне")
                if (params == null) stopSelf()
                return START_NOT_STICKY
            }
            restart(p, code, data)
            return START_NOT_STICKY
        }
        if (checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            postStatus("Нет разрешения на камеру — открой приложение")
            stopSelf()
            return START_NOT_STICKY
        }
        if (p != params) restart(p, 0, null)
        return START_NOT_STICKY
    }

    private fun restart(p: Params, projectionCode: Int, projection: Intent?) {
        shutdown()
        try {
            // Canvas of the stream: the camera mode, or turned 90° when the PC wants 9:16. The screen is always 16:9.
            val screen = projection != null
            val vertical = p.vertical && !screen
            val cw = if (vertical) p.height else p.width
            val ch = if (vertical) p.width else p.height
            val header = Protocol.sessionHeader(cw, ch, p.fps, 0)
            val onKey = { streamer?.requestKeyFrame(); Unit }
            val wifi = WifiConfig.enabled(this)
            val onConnect = { main.post { wake() }; Unit }
            val pin = if (wifi) WifiConfig.pin(this) else null
            val guard = PinGuard()  // one counter and lock for 28700 (Wi-Fi) and 28703
            val list = mutableListOf(
                StreamServer(Protocol.PORT, framed = true, header, onKey, onCanvas, pin, onConnect, guard),
                StreamServer(Protocol.RAW_PORT, framed = false, header, onKey, onConnect = onConnect),
            )
            if (pin != null) {
                // Monitor (28703): the half-size stream is a second encoder, canvas / 2 (kept even).
                val sw = (cw / 2) and 1.inv()
                val sh = (ch / 2) and 1.inv()
                val headerSmall = Protocol.sessionHeader(sw, sh, p.fps, 0)
                val onKeyMon = { (if (monitor?.monitorCompressed == true) smallEnc?.requestKeyFrame() else streamer?.requestKeyFrame()); Unit }
                val m = StreamServer(Protocol.MONITOR_PORT, framed = true, header, onKeyMon, {}, pin, onConnect, guard,
                    isMonitor = true, headerSmall = headerSmall, onMonitorChange = { reconcileSmall() })
                monitor = m
                list += m
            }
            servers = list
            if (wifi) {
                discovery = Discovery(WifiConfig.deviceName(this), Protocol.PORT, Protocol.MONITOR_PORT)
                val wm = applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager
                wifiLock = wm.createWifiLock(WifiManager.WIFI_MODE_FULL_LOW_LATENCY, "WebCam:wifi").apply { acquire() }
            }
            if (projection != null) {
                // The consent is single use: the projection lives as long as the stream, the source may sleep and wake on it.
                val mp = getSystemService(MediaProjectionManager::class.java).getMediaProjection(projectionCode, projection)
                    ?: throw IllegalStateException("нет разрешения на захват экрана")
                mp.registerCallback(object : MediaProjection.Callback() {
                    override fun onStop() { if (this@StreamService.projection === mp) postStatus("Захват экрана остановлен системой") }
                }, main)
                this.projection = mp
            }
            canvasW = cw; canvasH = ch
            params = p
            startSource()
            instance = this
            wakeLock = (getSystemService(Context.POWER_SERVICE) as PowerManager)
                .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "WebCam:stream").apply { acquire() }
            postStatus("Запуск…")
            idleSince = SystemClock.elapsedRealtime()
            main.postDelayed(watch, 1000)
        } catch (e: Exception) {
            android.util.Log.e("WebCam", "start failed", e)
            shutdown()
            postStatus("Не запустилось: ${e.message}")
            stopSelf()
        }
    }

    /**
     * Makes the half-size encoder exist exactly while a monitor that asked for it is connected (called from anywhere, runs on
     * its own thread): the PC's encoder and stream are never touched. No second encoder possible → the monitor gets the full stream.
     */
    private fun reconcileSmall() {
        smallExec.execute {
            synchronized(smallLock) {
                val m = monitor ?: return@execute
                val st = streamer ?: return@execute
                val p = params ?: return@execute
                val want = m.wantsSmall
                if (want && smallEnc == null) {
                    var e: H264Encoder? = null
                    try {
                        val caps = android.media.MediaCodecList(android.media.MediaCodecList.REGULAR_CODECS).codecInfos
                            .filter { it.isEncoder && it.supportedTypes.contains(android.media.MediaFormat.MIMETYPE_VIDEO_AVC) }
                            .map { it.getCapabilitiesForType(android.media.MediaFormat.MIMETYPE_VIDEO_AVC).maxSupportedInstances }
                        android.util.Log.i("WebCam", "avc encoders max instances: $caps")
                        val sw = (canvasW / 2) and 1.inv()
                        val sh = (canvasH / 2) and 1.inv()
                        e = H264Encoder(sw, sh, p.fps, maxOf(1_500_000, p.bitrate / 4), listOf(m), "монитор",
                            if (st is ScreenStreamer) 100_000 else 0, {}, small = true)
                        if (!st.setCompressed(e)) throw IllegalStateException("source refused the second encoder")
                        smallEnc = e
                        android.util.Log.i("WebCam", "monitor: half-size encoder ${sw}x$sh started")
                    } catch (ex: Throwable) {
                        android.util.Log.w("WebCam", "monitor: no half-size encoder, full stream instead", ex)
                        try { e?.stop() } catch (_: Throwable) {}
                        m.fallbackFull()
                    }
                } else if (!want && smallEnc != null) {
                    try { st.setCompressed(null) } catch (_: Throwable) {}
                    smallEnc = null
                    android.util.Log.i("WebCam", "monitor: half-size encoder stopped")
                }
            }
        }
    }

    /** Builds and starts camera/screen + encoder for the current [params] on the existing servers. */
    private fun startSource() {
        val p = params ?: return
        val status = { s: String -> postStatus(s); Unit }
        val mp = projection
        val st: Streamer = if (mp != null) {
            // Screen: repeat the last frame after 100 ms of no changes, so the PC keeps getting frames.
            ScreenStreamer(this, mp, H264Encoder(p.width, p.height, p.fps, p.bitrate, servers, "экран", 100_000, status))
        } else {
            CameraStreamer(this, p.cameraId, p.width, p.height,
                H264Encoder(canvasW, canvasH, p.fps, p.bitrate, servers, "камера", 0, status), status)
        }
        streamer = st
        try {
            st.start()
        } catch (e: Exception) {
            streamer = null
            try { st.stop() } catch (_: Exception) {}
            throw e
        }
        st.setPreviewMirror(previewMirror)
        getSharedPreferences("settings", MODE_PRIVATE).let { p ->
            st.setLight(p.getBoolean("light", false))
            st.setManual(p.getBoolean("afAuto", true), p.getInt("focus", 50), p.getBoolean("aeAuto", true), p.getInt("exp", 50))
        }
        previewSurface?.let { st.setPreview(it) }
        paused = false
    }

    /**
     * No client for [IDLE_PAUSE_MS] and no on-phone preview: the source stops capturing (the camera device stays open idle,
     * see [CameraStreamer.pause]); the encoder, servers, Wi-Fi search and PIN go on.
     */
    private fun pauseSource() {
        val st = streamer ?: return
        st.pause()
        paused = true
        android.util.Log.i("WebCam", "source paused")
        postStatus("Ждём ПК (камера на паузе)")
    }

    /** From [WakeReceiver] (main thread). */
    fun wakeFromOutside() = wake()

    /** A client connected or the preview opened: start capturing again if it sleeps. */
    private fun wake() {
        if (!paused) return
        val st = streamer ?: return
        val t = SystemClock.elapsedRealtime()
        try {
            st.resume()
            paused = false
            idleSince = SystemClock.elapsedRealtime()
            android.util.Log.i("WebCam", "source resumed in ${idleSince - t} ms")
            postStatus("Запуск…")
        } catch (e: Exception) {
            android.util.Log.e("WebCam", "resume failed", e)
            shutdown()
            postStatus("Не запустилось: ${e.message}")
            stopSelf()
        }
    }

    /** Once a second: counts how long nobody has been connected. */
    private val watch = object : Runnable {
        override fun run() {
            if (params == null) return
            val now = SystemClock.elapsedRealtime()
            val busy = servers.any { it.connected } || previewSurface != null
            if (busy || paused) idleSince = now
            else if (now - idleSince >= IDLE_PAUSE_MS) pauseSource()
            main.postDelayed(this, 1000)
        }
    }

    /** Preview surface from the activity (null when it goes to the background). */
    private var previewMirror = true
    fun setPreviewMirror(on: Boolean) { previewMirror = on; streamer?.setPreviewMirror(on) }

    fun setLight(on: Boolean) { streamer?.setLight(on) }

    /** Focus and exposure from the saved settings (or [afAuto] etc. right from the sliders). */
    fun setManual(afAuto: Boolean, focus: Int, aeAuto: Boolean, exposure: Int) { streamer?.setManual(afAuto, focus, aeAuto, exposure) }

    fun setPreview(s: Surface?) {
        previewSurface = s
        streamer?.setPreview(s)
        if (s != null) wake()
    }

    /** PC chose the canvas (protocol v2): a different one rebuilds the encoder and drops the connection. */
    private val onCanvas = { vertical: Boolean ->
        main.post {
            val cur = params
            if (cur != null && cur.cameraId != SOURCE_SCREEN && cur.vertical != vertical) restart(cur.copy(vertical = vertical), 0, null)
        }
        Unit
    }

    private fun shutdown() {
        main.removeCallbacks(watch)
        paused = false
        synchronized(smallLock) { streamer?.stop(); streamer = null; smallEnc = null }
        monitor = null
        projection?.stop(); projection = null
        servers.forEach { it.close() }; servers = emptyList()
        wakeLock?.let { if (it.isHeld) it.release() }; wakeLock = null
        wifiLock?.let { if (it.isHeld) it.release() }; wifiLock = null
        discovery?.close(); discovery = null
        params = null
    }

    override fun onDestroy() {
        shutdown()
        instance = null
        postStatus("Остановлено")
        super.onDestroy()
    }

    private fun postStatus(s: String) = main.post {
        if (s != lastStatus && !s.startsWith("Ждёт") && !s.contains("подключён")) android.util.Log.i("WebCam", s)
        if (s.contains("→кодер") && System.currentTimeMillis() - lastStatLog > 5000) {
            lastStatLog = System.currentTimeMillis()
            android.util.Log.i("WebCam", "stat: $s")
        }
        lastStatus = s
        statusListener?.invoke(s)
    }

    private fun notification(p: Params): Notification {
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel(CHANNEL, "Трансляция", NotificationManager.IMPORTANCE_LOW))
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        val stop = PendingIntent.getService(this, 1, Intent(this, StreamService::class.java).setAction(ACTION_STOP), PendingIntent.FLAG_IMMUTABLE)
        return Notification.Builder(this, CHANNEL)
            .setSmallIcon(android.R.drawable.ic_menu_camera)
            .setContentTitle("WebCam: трансляция")
            .setContentText("Камера ${p.cameraId} · ${p.width}×${p.height}${if (p.vertical) " (вертикально)" else ""} · ${p.fps} fps")
            .setOngoing(true)
            .setContentIntent(open)
            .addAction(Notification.Action.Builder(
                Icon.createWithResource(this, android.R.drawable.ic_menu_close_clear_cancel), "Стоп", stop).build())
            .build()
    }
}

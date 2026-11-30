package com.dukered.webcam

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.content.SharedPreferences
import android.graphics.Color
import android.graphics.Matrix
import android.graphics.SurfaceTexture
import android.media.MediaCodec
import android.media.MediaCodecList
import android.media.MediaFormat
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.text.InputType
import android.view.Gravity
import android.view.Surface
import android.view.TextureView
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.view.WindowManager
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.ScrollView
import android.widget.TextView
import java.io.DataInputStream
import java.io.IOException
import java.net.ConnectException
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.NetworkInterface
import java.net.Socket
import java.net.SocketTimeoutException
import java.nio.ByteBuffer
import java.util.concurrent.atomic.AtomicLong

/**
 * "Монитор": this device shows the stream of another phone running WebCam (docs/protocol.md, "Монитор (порт 28703)").
 * Works from Android 5.0: only sockets, a hardware H.264 decoder and a TextureView. Nothing of the camera is touched.
 * The device may have no adb, so every stage and every error is shown on the screen.
 */
class MonitorActivity : Activity() {

    private class Phone(val ip: String, val port: Int, val name: String) {
        override fun toString() = "$name — $ip"
    }

    private lateinit var prefs: SharedPreferences
    private val ui = Handler(Looper.getMainLooper())

    // picker
    private lateinit var picker: ScrollView
    private lateinit var info: TextView
    private lateinit var list: ListView
    private lateinit var ipEdit: EditText
    private lateinit var pinEdit: EditText
    private lateinit var pickCompress: CheckBox
    private val phones = ArrayList<Phone>()
    private lateinit var listAdapter: ArrayAdapter<Phone>
    private var scanning = false
    private var pickedPort = Protocol.MONITOR_PORT

    // viewer
    private lateinit var viewer: FrameLayout
    private lateinit var texture: TextureView
    private lateinit var noSignal: TextView
    private lateinit var panel: LinearLayout
    private lateinit var statusLine: TextView
    private lateinit var mirrorBox: CheckBox
    private lateinit var rotBtn: Button
    private lateinit var compressBox: CheckBox
    private var surface: Surface? = null
    private var rotDeg = 0
    private var mirror = false

    // session
    @Volatile private var session: Session? = null
    private var phoneName = ""
    private var ipNow = ""
    private var curPort = Protocol.MONITOR_PORT
    private var videoW = 0
    private var videoH = 0
    private var notice = ""            // "сжатие недоступно" etc.
    private var stage = ""             // connection stage / last error, shown in the status line
    private var viewing = false
    private val frames = AtomicLong()  // frames shown since the start of the session
    private var lastFrames = 0L
    private var lastFrameAt = 0L       // uptime of the last shown frame
    private var fps = 0f
    private var lastTick = 0L
    private var decoderName = ""

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = getSharedPreferences("monitor", Context.MODE_PRIVATE)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON or WindowManager.LayoutParams.FLAG_FULLSCREEN)
        actionBar?.hide()
        Thread.setDefaultUncaughtExceptionHandler { _, e ->
            // no adb on the tablet: keep the crash and show it at the next start
            prefs.edit().putString("crash", android.util.Log.getStackTraceString(e).take(1500)).commit()
            android.os.Process.killProcess(android.os.Process.myPid())
        }
        try {
            buildUi()
            showPicker(prefs.getString("crash", null)?.let { prefs.edit().remove("crash").apply(); "Прошлый запуск упал:\n$it" })
            scan()
        } catch (e: Throwable) {
            setContentView(TextView(this).apply { setPadding(24, 24, 24, 24); textSize = 13f; setTextColor(Color.WHITE)
                text = "Ошибка запуска монитора:\n" + android.util.Log.getStackTraceString(e) })
        }
    }

    // ---- UI ----

    private fun buildUi() {
        val d = resources.displayMetrics.density
        // picker
        info = TextView(this).apply { textSize = 13f }
        list = ListView(this)
        listAdapter = ArrayAdapter(this, android.R.layout.simple_list_item_1, phones)
        list.adapter = listAdapter
        list.setOnItemClickListener { _, _, pos, _ ->
            val p = phones[pos]
            ipEdit.setText(p.ip); pickedPort = p.port
            pinEdit.setText(prefs.getString("pin.${p.ip}", "")); syncPickCompress(p.ip)
        }
        ipEdit = EditText(this).apply { hint = "IP телефона, например 192.168.1.8"; inputType = InputType.TYPE_CLASS_TEXT; setSingleLine() }
        pinEdit = EditText(this).apply { hint = "PIN (6 цифр, виден в приложении на телефоне с камерой)"; inputType = InputType.TYPE_CLASS_NUMBER; setSingleLine() }
        pickCompress = CheckBox(this).apply { text = "Сжимать (поток вдвое меньше по каждой стороне)" }
        val scanBtn = Button(this).apply { text = "Найти телефоны"; setOnClickListener { scan() } }
        val goBtn = Button(this).apply { text = "Подключиться"; setOnClickListener { connectFromPicker() } }
        val camBtn = Button(this).apply {
            text = "Режим камеры"
            visibility = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) View.VISIBLE else View.GONE
            setOnClickListener {
                getSharedPreferences("settings", Context.MODE_PRIVATE).edit().putString("mode", "camera").apply()
                startActivity(Intent(this@MonitorActivity, MainActivity::class.java)); finish()
            }
        }
        val camNote = TextView(this).apply {
            textSize = 12f
            visibility = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) View.GONE else View.VISIBLE
            text = "Камера и экран на этом устройстве недоступны: нужен Android 10+ (здесь ${Build.VERSION.RELEASE}). Доступен только режим «Монитор»."
        }
        val col = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding((16 * d).toInt(), (16 * d).toInt(), (16 * d).toInt(), (16 * d).toInt())
            addView(TextView(this@MonitorActivity).apply { text = "Монитор WebCam"; textSize = 20f })
            addView(info)
            addView(camNote)
            addView(scanBtn)
            addView(list, LinearLayout.LayoutParams(MATCH_PARENT, (150 * d).toInt()))
            addView(ipEdit); addView(pinEdit); addView(pickCompress)
            addView(LinearLayout(this@MonitorActivity).apply {
                addView(goBtn, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
                addView(camBtn, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
            })
        }
        picker = ScrollView(this).apply { addView(col) }

        // viewer
        texture = TextureView(this).apply {
            surfaceTextureListener = object : TextureView.SurfaceTextureListener {
                override fun onSurfaceTextureAvailable(st: SurfaceTexture, w: Int, h: Int) {
                    surface = Surface(st); applyTransform()
                    // the surface was lost (home button, screen off): connect again
                    if (viewing && session == null) resume()
                }
                override fun onSurfaceTextureSizeChanged(st: SurfaceTexture, w: Int, h: Int) { applyTransform() }
                override fun onSurfaceTextureDestroyed(st: SurfaceTexture): Boolean {
                    session?.stop(); session = null
                    surface?.release(); surface = null
                    return true
                }
                override fun onSurfaceTextureUpdated(st: SurfaceTexture) {}
            }
        }
        noSignal = TextView(this).apply { textSize = 18f; gravity = Gravity.CENTER; setTextColor(Color.WHITE); setPadding(32, 32, 32, 32) }
        statusLine = TextView(this).apply { textSize = 12f; setTextColor(Color.WHITE) }
        mirror = prefs.getBoolean("mirror", false)
        rotDeg = prefs.getInt("rot", 0)
        mirrorBox = CheckBox(this).apply {
            text = "Зеркало"; isChecked = mirror; setTextColor(Color.WHITE)
            setOnCheckedChangeListener { _, on -> mirror = on; prefs.edit().putBoolean("mirror", on).apply(); applyTransform() }
        }
        rotBtn = Button(this).apply {
            text = "Поворот $rotDeg°"
            setOnClickListener { rotDeg = (rotDeg + 90) % 360; text = "Поворот $rotDeg°"; prefs.edit().putInt("rot", rotDeg).apply(); applyTransform() }
        }
        compressBox = CheckBox(this).apply {
            text = "Сжимать"; setTextColor(Color.WHITE)
            setOnCheckedChangeListener { _, on -> if (viewing && on != compressNow()) onCompressToggled(on) }
        }
        val stopBtn = Button(this).apply { text = "Отключиться"; setOnClickListener { disconnect(null) } }
        panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(0xB0000000.toInt())
            setPadding(16, 8, 16, 8)
            addView(LinearLayout(this@MonitorActivity).apply {
                gravity = Gravity.CENTER_VERTICAL
                addView(mirrorBox); addView(rotBtn); addView(compressBox); addView(stopBtn)
            })
            addView(statusLine)
        }
        viewer = FrameLayout(this).apply {
            setBackgroundColor(Color.BLACK)
            addView(texture, FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT))
            addView(noSignal, FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT))
            addView(panel, FrameLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT, Gravity.TOP))
            setOnClickListener { panel.visibility = if (panel.visibility == View.VISIBLE) View.GONE else View.VISIBLE }
        }
        // the panel's own taps must not hide it; the noSignal lets taps through to the viewer
        noSignal.isClickable = false
    }


    private fun showPicker(message: String?) {
        viewing = false
        setContentView(picker)
        val last = prefs.getString("lastIp", "") ?: ""
        if (ipEdit.text.isEmpty()) { ipEdit.setText(last); pinEdit.setText(prefs.getString("pin.$last", "")) }
        syncPickCompress(ipEdit.text.toString())
        info.text = (message?.let { it + "\n\n" } ?: "") + deviceInfo()
        hideSystemUi(false)
    }

    private fun deviceInfo(): String {
        val dec = decoderInfo()
        return "Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT}), ${Build.MANUFACTURER} ${Build.MODEL}\nДекодер H.264: ${dec.first}; 1080p30: ${if (dec.second) "да" else "нет"}"
    }

    private fun syncPickCompress(ip: String) { pickCompress.isChecked = compressFor(ip) }

    private fun showViewer() {
        viewing = true
        setContentView(viewer)
        panel.visibility = View.VISIBLE
        hideSystemUi(true)
    }

    private fun hideSystemUi(hide: Boolean) {
        if (Build.VERSION.SDK_INT >= 19)
            window.decorView.systemUiVisibility = if (hide)
                View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
                    View.SYSTEM_UI_FLAG_LAYOUT_STABLE else View.SYSTEM_UI_FLAG_VISIBLE
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus && viewing) hideSystemUi(true)
    }

    @android.annotation.SuppressLint("GestureBackNavigation")  // the monitor targets old devices (Android 5+); back key is enough there
    override fun onBackPressed() {
        if (viewing) disconnect(null) else super.onBackPressed()
    }

    override fun onDestroy() {
        super.onDestroy()
        session?.stop(); session = null
    }

    // ---- decoder capabilities and per-device settings ----

    /** (name of the default H.264 decoder, does it support 1920x1080 at 30 fps). */
    private fun decoderInfo(): Pair<String, Boolean> {
        var c: MediaCodec? = null
        return try {
            c = MediaCodec.createDecoderByType("video/avc")
            val caps = c.codecInfo.getCapabilitiesForType("video/avc").videoCapabilities
            Pair(c.name, caps.areSizeAndRateSupported(1920, 1080, 30.0))
        } catch (e: Throwable) {
            Pair("не удалось узнать (${e.javaClass.simpleName})", false)
        } finally { try { c?.release() } catch (_: Throwable) {} }
    }

    private fun compressFor(ip: String): Boolean =
        if (prefs.contains("compress.$ip")) prefs.getBoolean("compress.$ip", false) else !decoderInfo().second

    private fun compressNow() = compressFor(ipNow)

    // ---- discovery ----

    private fun scan() {
        if (scanning) return
        scanning = true
        info.append("\nПоиск телефонов…")
        Thread {
            val found = LinkedHashMap<String, Phone>()
            var err: String? = null
            try {
                val sock = DatagramSocket(null).apply { reuseAddress = true; broadcast = true; bind(InetSocketAddress(0)); soTimeout = 300 }
                val targets = LinkedHashSet<String>().apply { add("255.255.255.255") }
                try {
                    for (ni in NetworkInterface.getNetworkInterfaces()) {
                        if (!ni.isUp || ni.isLoopback) continue
                        for (ia in ni.interfaceAddresses) ia.broadcast?.hostAddress?.let { targets.add(it) }
                    }
                } catch (_: Exception) {}
                val q = "WCAM-M?".toByteArray(Charsets.US_ASCII)
                for (round in 0 until 2) {  // twice: the first broadcast may be lost while Wi-Fi wakes up
                    for (t in targets) try { sock.send(DatagramPacket(q, q.size, InetAddress.getByName(t), Protocol.DISCOVERY_PORT)) } catch (_: IOException) {}
                    val end = SystemClock.uptimeMillis() + 1000
                    val buf = ByteArray(256)
                    while (SystemClock.uptimeMillis() < end) {
                        val p = DatagramPacket(buf, buf.size)
                        try { sock.receive(p) } catch (_: SocketTimeoutException) { continue }
                        if (p.length >= 9 && String(p.data, 0, 7, Charsets.US_ASCII) == "WCAM-M!") {
                            val port = ((p.data[7].toInt() and 0xFF) shl 8) or (p.data[8].toInt() and 0xFF)
                            val ip = p.address.hostAddress ?: continue
                            found[ip] = Phone(ip, port, String(p.data, 9, p.length - 9, Charsets.UTF_8))
                        }
                    }
                }
                sock.close()
            } catch (e: Throwable) { err = "${e.javaClass.simpleName}: ${e.message}" }
            ui.post {
                scanning = false
                phones.clear(); phones.addAll(found.values); listAdapter.notifyDataSetChanged()
                if (!viewing) info.text = (if (err != null) "Поиск: ошибка $err\n\n" else
                    if (found.isEmpty()) "Телефоны не найдены (Wi-Fi включён в приложении телефона? трансляция идёт?) — введите IP вручную.\n\n" else "") + deviceInfo()
            }
        }.start()
    }

    // ---- connect ----

    private fun connectFromPicker() {
        val raw = ipEdit.text.toString().trim()
        val pin = pinEdit.text.toString().trim()
        if (raw.isEmpty()) { info.text = "Введите IP телефона.\n\n" + deviceInfo(); return }
        if (pin.length != 6) { info.text = "PIN — 6 цифр (виден в приложении на телефоне с камерой).\n\n" + deviceInfo(); return }
        val ip: String; var port = pickedPort
        if (raw.contains(":")) { ip = raw.substringBefore(":"); port = raw.substringAfter(":").toIntOrNull() ?: Protocol.MONITOR_PORT } else ip = raw
        val name = phones.firstOrNull { it.ip == ip }?.name ?: ip
        prefs.edit().putString("lastIp", ip).putString("pin.$ip", pin).putBoolean("compress.$ip", pickCompress.isChecked).apply()
        startSession(ip, port, name, pin)
    }

    private fun startSession(ip: String, port: Int, name: String, pin: String) {
        session?.stop()
        ipNow = ip; curPort = port; phoneName = name
        videoW = 0; videoH = 0; notice = ""; fps = 0f
        frames.set(0); lastFrames = 0; lastFrameAt = 0
        stage = "Подключение…"
        showViewer()
        compressBox.isChecked = compressFor(ip)
        applyTransform()
        val s = Session(ip, port, pin, compressFor(ip))
        session = s
        s.start()
        lastTick = SystemClock.uptimeMillis()
        ui.removeCallbacks(tick); ui.post(tick)
    }

    private fun resume() {
        val s = Session(ipNow, curPort, prefs.getString("pin.$ipNow", "") ?: "", compressFor(ipNow))
        session = s
        stage = "Возврат к потоку…"
        s.start()
    }

    private fun onCompressToggled(on: Boolean) {
        prefs.edit().putBoolean("compress.$ipNow", on).apply()
        val old = session ?: return
        val pin = prefs.getString("pin.$ipNow", "") ?: ""
        old.stop()
        // the phone closes the monitor's connection by itself on a new mode; we connect again with the new command
        val port = old.port
        val s = Session(ipNow, port, pin, on)
        session = s
        videoW = 0; videoH = 0; notice = ""; frames.set(0); lastFrames = 0; lastFrameAt = 0
        stage = "Смена режима «Сжимать»…"
        s.start()
    }

    private fun disconnect(message: String?) {
        session?.stop(); session = null
        ui.removeCallbacks(tick)
        showPicker(message)
    }

    private val tick = object : Runnable {
        override fun run() {
            if (!viewing) return
            val now = SystemClock.uptimeMillis()
            val f = frames.get()
            if (now - lastTick >= 900) {
                fps = (f - lastFrames) * 1000f / (now - lastTick)
                lastFrames = f; lastTick = now
            }
            val live = f > 0 && now - lastFrameAt < 1500
            noSignal.text = if (live) "" else "Нет сигнала\n" + stage
            statusLine.text = buildString {
                append(phoneName).append(" (").append(ipNow).append(")")
                if (videoW > 0) append(" · ").append(videoW).append("×").append(videoH)
                append(" · ").append("%.1f".format(fps)).append(" fps")
                if (notice.isNotEmpty()) append(" · ").append(notice)
                append("\n").append(stage)
                if (decoderName.isNotEmpty()) append(" · ").append(decoderName)
            }
            ui.postDelayed(this, 250)
        }
    }

    // ---- display transform: fit with bars, mirror, rotDeg ----

    private fun applyTransform() {
        if (!::texture.isInitialized) return
        val w = texture.width.toFloat(); val h = texture.height.toFloat()
        if (w <= 0 || h <= 0) return
        val m = Matrix()
        if (videoW > 0 && videoH > 0) {
            val rotated = rotDeg % 180 != 0
            val dispW = (if (rotated) videoH else videoW).toFloat()
            val dispH = (if (rotated) videoW else videoH).toFloat()
            val k = minOf(w / dispW, h / dispH)
            // TextureView stretches the picture to the view: undo that, then rotate, then mirror (on the screen, left-right)
            m.setScale(videoW * k / w, videoH * k / h, w / 2, h / 2)
            m.postRotate(rotDeg.toFloat(), w / 2, h / 2)
            if (mirror) m.postScale(-1f, 1f, w / 2, h / 2)
        }
        texture.setTransform(m)
    }

    // ---- the connection ----

    /** One connection with automatic reconnects; runs on its own thread. [stop] ends it for good. */
    private inner class Session(val ip: String, val port: Int, private val pin: String, private val compress: Boolean) {
        @Volatile private var stopped = false
        @Volatile private var sock: Socket? = null
        @Volatile private var codec: MediaCodec? = null
        private var thread: Thread? = null

        fun start() { thread = Thread({ runLoop() }, "monitor-net").also { it.isDaemon = true; it.start() } }

        fun stop() {
            stopped = true
            try { sock?.close() } catch (_: Throwable) {}
            thread?.interrupt()
        }

        private fun post(block: () -> Unit) { if (!stopped) ui.post { if (session === this) block() } }
        private fun stage(s: String) = post { stage = s }

        private fun runLoop() {
            var failures = 0
            while (!stopped) {
                var pause = 2000L
                try {
                    val surf = waitSurface()
                    if (stopped || surf == null) return
                    runOnce(surf)
                    failures = 0
                    stage("Соединение закрыто телефоном (смена режима/холста?), переподключение…")
                    pause = 800
                } catch (e: WrongPin) {
                    post { disconnect("Неверный PIN. Повторных попыток нет (5 неверных подряд блокируют телефон на 60 с). Введите PIN заново.") }
                    return
                } catch (e: ConnectException) {
                    failures++
                    stage("Телефон $ip:$port не принимает соединение: Wi-Fi выключен в приложении, трансляция не запущена или другой адрес. Повтор через 3 с…")
                    pause = 3000
                } catch (e: Throwable) {
                    if (stopped) return
                    failures++
                    stage(describe(e) + ". Повтор через 2 с…")
                }
                closeQuietly()
                try { Thread.sleep(pause) } catch (_: InterruptedException) { return }
            }
        }

        private fun describe(e: Throwable) = when (e) {
            is SocketTimeoutException -> "Телефон долго молчит (таймаут)"
            is Locked -> e.message ?: "Блокировка"
            is IOException -> "Сеть: ${e.javaClass.simpleName} ${e.message ?: ""}".trim()
            else -> "Ошибка ${e.javaClass.simpleName}: ${e.message}\n" + e.stackTrace.take(4).joinToString("\n")
        }

        private fun waitSurface(): Surface? {
            var n = 0
            while (!stopped) {
                val s = surface
                if (s != null && s.isValid) return s
                if (++n > 100) { stage("Нет поверхности экрана (TextureView не готов)"); n = 0 }
                try { Thread.sleep(50) } catch (_: InterruptedException) { return null }
            }
            return null
        }

        private fun closeQuietly() {
            try { sock?.close() } catch (_: Throwable) {}
            sock = null
            val c = codec; codec = null
            if (c != null) { try { c.stop() } catch (_: Throwable) {}; try { c.release() } catch (_: Throwable) {} }
        }

        private fun runOnce(surf: Surface) {
            stage("Подключение к $ip:$port…")
            val s = Socket()
            sock = s
            s.tcpNoDelay = true
            s.connect(InetSocketAddress(ip, port), 4000)
            s.soTimeout = 5000
            val inp = DataInputStream(s.getInputStream().buffered(1 shl 16))
            val out = s.getOutputStream()
            stage("Проверка PIN…")
            val magic = ByteArray(4)
            try { inp.readFully(magic) } catch (e: java.io.EOFException) {
                throw Locked("Телефон сразу закрыл соединение: блокировка после неверных PIN (60 с) или Wi-Fi выключен в приложении")
            }
            if (String(magic, Charsets.US_ASCII) != "WAUT") throw IOException("не WebCam на $ip:$port (ответ ${String(magic, Charsets.ISO_8859_1)})")
            val nonce = ByteArray(16); inp.readFully(nonce)
            out.write(Protocol.hmac(pin, nonce))
            // the mode right after the PIN answer: the phone sends nothing until it knows it
            out.write(if (compress) Protocol.CMD_COMPRESS else Protocol.CMD_FULL)
            out.flush()
            stage("Ждём заголовок сеанса…")
            val hdr = ByteArray(Protocol.SESSION_HEADER)
            try { inp.readFully(hdr) } catch (e: java.io.EOFException) { throw WrongPin() }
            val bb = ByteBuffer.wrap(hdr)
            val m = ByteArray(4); bb.get(m)
            if (String(m, Charsets.US_ASCII) != "WCAM") throw IOException("плохой заголовок сеанса")
            val ver = bb.short.toInt(); bb.short
            val w = bb.int; val h = bb.int; val rate = bb.int
            if (w <= 0 || h <= 0 || w > 4096 || h > 4096) throw IOException("странный размер кадра ${w}x$h")
            val unavailable = compress && maxOf(w, h) > 1000
            post { videoW = w; videoH = h; notice = if (unavailable) "сжатие недоступно" else ""; applyTransform() }
            stage("Запуск декодера (${w}×$h, v$ver, ${rate} fps)…")
            val dec = startDecoder(surf, w, h, rate)
            codec = dec
            post { decoderName = dec.name }
            val outThread = Thread({ drain(dec) }, "monitor-out").also { it.isDaemon = true; it.start() }
            stage("Приём…")
            s.soTimeout = 5000
            try {
                val ph = ByteArray(Protocol.PACKET_HEADER)
                var buf = ByteArray(1 shl 18)
                var needKey = false
                while (!stopped) {
                    inp.readFully(ph)
                    val pb = ByteBuffer.wrap(ph)
                    val pts = pb.long; val flags = pb.int; val len = pb.int
                    if (len < 0 || len > 16 * 1024 * 1024) throw IOException("плохая длина пакета $len")
                    if (buf.size < len) buf = ByteArray(len)
                    inp.readFully(buf, 0, len)
                    val config = flags and Protocol.FLAG_CONFIG != 0
                    val key = flags and Protocol.FLAG_KEY != 0
                    if (needKey && !key && !config) continue
                    if (!feed(dec, buf, len, pts, config, key)) {
                        // decoder did not take the packet: wait for the next key frame, ask for one
                        needKey = true
                        out.write(Protocol.CMD_KEYFRAME); out.flush()
                    } else if (key) needKey = false
                }
            } finally {
                outThread.interrupt()
            }
        }

        /** True if the packet went into the decoder. */
        private fun feed(dec: MediaCodec, data: ByteArray, len: Int, pts: Long, config: Boolean, key: Boolean): Boolean {
            val i = dec.dequeueInputBuffer(if (config || key) 100_000 else 20_000)
            if (i < 0) return false
            val ib = dec.getInputBuffer(i) ?: return false
            if (len > ib.capacity()) { dec.queueInputBuffer(i, 0, 0, pts, 0); return false }
            ib.clear(); ib.put(data, 0, len)
            val fl = (if (config) MediaCodec.BUFFER_FLAG_CODEC_CONFIG else 0) or (if (key) MediaCodec.BUFFER_FLAG_KEY_FRAME else 0)
            dec.queueInputBuffer(i, 0, len, pts, fl)
            return true
        }

        /** Output side: every decoded frame goes to the screen at once, no queue of our own. */
        private fun drain(dec: MediaCodec) {
            val info = MediaCodec.BufferInfo()
            try {
                while (!stopped) {
                    val i = dec.dequeueOutputBuffer(info, 20_000)
                    if (i >= 0) {
                        val shown = info.size > 0
                        dec.releaseOutputBuffer(i, shown)
                        if (shown) { frames.incrementAndGet(); lastFrameAt = SystemClock.uptimeMillis() }
                    }
                    // INFO_OUTPUT_FORMAT_CHANGED etc. need no handling: the surface takes the picture as is
                }
            } catch (_: IllegalStateException) {
                // the codec was stopped by the connection thread
            } catch (e: Throwable) {
                stage("Декодер: ${e.javaClass.simpleName} ${e.message}")
            }
        }

        private fun startDecoder(surf: Surface, w: Int, h: Int, fps: Int): MediaCodec {
            fun format(extra: Boolean): MediaFormat = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, w, h).apply {
                setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, maxOf(1 shl 19, w * h))
                if (extra) {
                    if (Build.VERSION.SDK_INT >= 30) setInteger("low-latency", 1)  // MediaFormat.KEY_LOW_LATENCY
                    else if (Build.VERSION.SDK_INT >= 23) {
                        setInteger("priority", 0)  // MediaFormat.KEY_PRIORITY: real time
                        setInteger("operating-rate", if (fps > 0) fps else 30)  // MediaFormat.KEY_OPERATING_RATE
                    }
                }
            }
            var last: Throwable? = null
            for (extra in listOf(true, false)) {
                var c: MediaCodec? = null
                try {
                    c = MediaCodec.createDecoderByType(MediaFormat.MIMETYPE_VIDEO_AVC)
                    c.configure(format(extra), surf, null, 0)
                    c.start()
                    return c
                } catch (e: Throwable) {
                    last = e
                    try { c?.release() } catch (_: Throwable) {}
                }
            }
            throw IOException("не удалось запустить декодер H.264: ${last?.javaClass?.simpleName} ${last?.message}")
        }
    }

    private class WrongPin : Exception()
    private class Locked(m: String) : IOException(m)
}

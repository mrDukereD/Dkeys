package com.dukered.webcam

import android.Manifest
import android.annotation.TargetApi
import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.content.Intent
import android.content.SharedPreferences
import android.content.pm.PackageManager
import android.graphics.SurfaceTexture
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraManager
import android.hardware.camera2.CameraMetadata
import android.media.MediaCodec
import android.media.MediaCodecList
import android.media.MediaFormat
import android.media.projection.MediaProjectionManager
import android.os.Build
import android.os.Bundle
import android.util.Size
import android.hardware.SensorManager
import android.view.OrientationEventListener
import android.view.Surface
import android.view.Gravity
import android.view.TextureView
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.widget.AdapterView
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.CheckBox
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.Spinner
import android.widget.TextView

/**
 * Picks a camera and a mode and starts/stops [StreamService]; shows its status and an optional preview.
 * From adb (DKeys): `am start -n com.dukered.webcam/.MainActivity --ez autostart true
 *   [--es camera 0] [--ei width 1920 --ei height 1080]` — starts streaming with the saved or given settings.
 */
@TargetApi(Build.VERSION_CODES.Q)  // the camera/screen UI; older devices are sent to MonitorActivity at once
class MainActivity : Activity() {

    /** A source: a camera, or the screen ([StreamService.SOURCE_SCREEN]). */
    /** A stream mode of a source: size and frame rate. */
    private class Mode(val size: Size, val fps: Int)

    private companion object {
        /** The frame rate of the high-speed mode (the camera runs at a multiple of it, every n-th frame is sent). */
        const val FAST_FPS = 60
    }

    /**
     * A source and its modes. A camera with a high-speed mode (P30 Pro: 120 fps at 1080p/720p) gets a 60 fps mode for
     * that size first (less delay, darker picture: exposure is at most 1/120 s) and its normal mode after it.
     */
    private class Cam(val id: String, val label: String, val modes: List<Mode>, val sensorOrientation: Int = 0, val front: Boolean = false,
                      val canFocus: Boolean = false, val canExpose: Boolean = false) {
        override fun toString() = label
        val isScreen get() = id == StreamService.SOURCE_SCREEN
    }

    private lateinit var prefs: SharedPreferences
    private lateinit var cams: List<Cam>
    private lateinit var status: TextView
    private lateinit var camSpin: Spinner
    private lateinit var sizeSpin: Spinner
    private lateinit var previewBox: CheckBox
    private lateinit var mirrorBox: CheckBox
    private lateinit var startBtn: Button
    private lateinit var wifiBox: CheckBox
    private lateinit var lightBox: CheckBox
    private lateinit var afBox: CheckBox
    private lateinit var aeBox: CheckBox
    private lateinit var focusBar: SeekBar
    private lateinit var expBar: SeekBar
    private lateinit var focusLabel: TextView
    private lateinit var expLabel: TextView
    private lateinit var previewRow: LinearLayout
    private lateinit var sliderCol: LinearLayout
    private lateinit var hint: TextView
    private var origBackground: android.graphics.drawable.Drawable? = null
    private lateinit var wifiInfo: TextView
    private lateinit var newPinBtn: Button
    private lateinit var texture: TextureView
    private lateinit var controls: LinearLayout
    private var devRot = 0
    private var controlsRot = 0f
    private var previewSurface: Surface? = null
    private var previewOwner: StreamService? = null
    private var resumed = false
    private var pendingAuto: Intent? = null
    private var pendingScreen: Mode? = null
    private var redirected = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = getSharedPreferences("settings", MODE_PRIVATE)
        // Camera and screen need Android 10+. Older devices, and a device whose last mode was "Монитор", open the monitor
        // at once (adb autostart of the camera always stays here). Nothing of the camera is touched in that case.
        val auto = intent?.getBooleanExtra("autostart", false) == true
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q || (!auto && prefs.getString("mode", "camera") == "monitor")) {
            redirected = true
            startActivity(Intent(this, MonitorActivity::class.java))
            finish()
            return
        }
        if (auto) prefs.edit().putString("mode", "camera").apply()
        actionBar?.hide()  // no "WebCam" title bar: the room goes to the preview
        cams = loadCameras()

        status = TextView(this).apply { textSize = 15f }
        camSpin = Spinner(this).apply {
            adapter = TintAdapter(cams)
            onItemSelectedListener = object : AdapterView.OnItemSelectedListener {
                override fun onItemSelected(p: AdapterView<*>?, v: View?, pos: Int, id: Long) { fillSizes(); updateUi() }
                override fun onNothingSelected(p: AdapterView<*>?) {}
            }
        }
        sizeSpin = Spinner(this)
        previewBox = CheckBox(this).apply {
            text = "Смотреть"
            isChecked = prefs.getBoolean("preview", true)
            setOnCheckedChangeListener { _, on -> prefs.edit().putBoolean("preview", on).apply(); syncPreview() }
        }
        mirrorBox = CheckBox(this).apply {
            text = "Зеркало"
            isChecked = prefs.getBoolean("mirror", true)
            setOnCheckedChangeListener { _, on -> prefs.edit().putBoolean("mirror", on).apply(); StreamService.instance?.setPreviewMirror(on) }
        }
        // "Зеркало" and "Свет" stand a bit to the right, both by the same offset, so they stay one under the other.
        mirrorBox.translationX = 40f
        wifiBox = CheckBox(this).apply {
            text = "Wi-Fi"
            isChecked = WifiConfig.enabled(this@MainActivity)
            setOnCheckedChangeListener { _, on -> WifiConfig.setEnabled(this@MainActivity, on); if (on) WifiConfig.pin(this@MainActivity); updateUi() }
        }
        wifiInfo = TextView(this).apply { textSize = 12f; setTextIsSelectable(true); setLines(2) }
        newPinBtn = Button(this).apply {
            text = "↻"  // ↻ new PIN
            textSize = 20f
            minWidth = 0; minimumWidth = 0; minHeight = 0; minimumHeight = 0
            setPadding(0, 0, 0, 0)
            setOnClickListener { WifiConfig.newPin(this@MainActivity); updateUi() }
        }
        startBtn = Button(this).apply { setOnClickListener { toggle() } }
        lightBox = CheckBox(this).apply {
            text = "Свет"  // back camera: torch; front camera: bright white screen
            isChecked = prefs.getBoolean("light", false)
            setOnCheckedChangeListener { _, on -> prefs.edit().putBoolean("light", on).apply(); StreamService.instance?.setLight(on); syncLight() }
        }
        lightBox.translationX = 40f
        // Focus and exposure: "Авто" or a fixed value from the slider (the slider is live only in the fixed mode).
        fun applyManual() {
            prefs.edit().putBoolean("afAuto", afBox.isChecked).putInt("focus", focusBar.progress)
                .putBoolean("aeAuto", aeBox.isChecked).putInt("exp", expBar.progress).apply()
            StreamService.instance?.setManual(afBox.isChecked, focusBar.progress, aeBox.isChecked, expBar.progress)
            syncManual()
        }
        val seek = object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(s: SeekBar?, p: Int, user: Boolean) { if (user) applyManual() }
            override fun onStartTrackingTouch(s: SeekBar?) {}
            override fun onStopTrackingTouch(s: SeekBar?) {}
        }
        focusLabel = TextView(this).apply { text = "Фокус"; textSize = 12f; gravity = Gravity.CENTER_HORIZONTAL }
        expLabel = TextView(this).apply { text = "Эксп."; textSize = 12f; gravity = Gravity.CENTER_HORIZONTAL }
        afBox = CheckBox(this).apply { isChecked = prefs.getBoolean("afAuto", true); setOnCheckedChangeListener { _, _ -> applyManual() } }
        aeBox = CheckBox(this).apply { isChecked = prefs.getBoolean("aeAuto", true); setOnCheckedChangeListener { _, _ -> applyManual() } }
        focusBar = SeekBar(this).apply { max = 100; progress = prefs.getInt("focus", 50); setOnSeekBarChangeListener(seek) }
        expBar = SeekBar(this).apply { max = 100; progress = prefs.getInt("exp", 50); setOnSeekBarChangeListener(seek) }
        // Phone capabilities: debugging only, hence a small "i".
        val capsBtn = Button(this).apply {
            text = "i"; textSize = 16f; isAllCaps = false
            minWidth = 0; minimumWidth = 0; minHeight = 0; minimumHeight = 0
            setPadding(0, 0, 0, 0)
            setOnClickListener { showCaps() }
        }
        texture = TextureView(this).apply {
            surfaceTextureListener = object : TextureView.SurfaceTextureListener {
                override fun onSurfaceTextureAvailable(st: SurfaceTexture, w: Int, h: Int) = syncPreview()
                override fun onSurfaceTextureSizeChanged(st: SurfaceTexture, w: Int, h: Int) {}
                override fun onSurfaceTextureDestroyed(st: SurfaceTexture): Boolean { detachPreview(); return true }
                override fun onSurfaceTextureUpdated(st: SurfaceTexture) {}
            }
        }
        hint = TextView(this).apply {
            textSize = 10.5f
            text = "На ПК: adb forward tcp:${Protocol.PORT} tcp:${Protocol.PORT} (DKeys) или " +
                "tcp:${Protocol.RAW_PORT} (ffplay, сырой H.264)."
        }

        run {
            val d = resources.displayMetrics.density
            for (cb in listOf(previewBox, mirrorBox, wifiBox, lightBox, afBox, aeBox)) { cb.minHeight = (34 * d).toInt(); cb.minimumHeight = cb.minHeight }
            startBtn.minHeight = 0; startBtn.minimumHeight = 0
            status.textSize = 13f
            status.maxLines = 1; status.ellipsize = android.text.TextUtils.TruncateAt.END
            // one line: the text shrinks (13 → 9 sp) instead of wrapping
            if (Build.VERSION.SDK_INT >= 26) status.setAutoSizeTextTypeUniformWithConfiguration(9, 13, 1, android.util.TypedValue.COMPLEX_UNIT_SP)
        }
        controls = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            addView(status)
            addView(LinearLayout(this@MainActivity).apply {
                addView(camSpin, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
                addView(sizeSpin, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
            })
            addView(LinearLayout(this@MainActivity).apply {
                addView(previewBox, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
                addView(mirrorBox, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
            })
            addView(LinearLayout(this@MainActivity).apply {
                gravity = Gravity.CENTER_VERTICAL
                addView(wifiBox)
                addView(wifiInfo, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f).apply { leftMargin = 12 })
                val d = resources.displayMetrics.density
                addView(newPinBtn, LinearLayout.LayoutParams((40 * d).toInt(), (40 * d).toInt()))
            })
            addView(LinearLayout(this@MainActivity).apply {
                gravity = Gravity.CENTER_VERTICAL
                // Two equal halves like the "Смотреть / Зеркало" row, so "Свет" stands right under "Зеркало".
                addView(startBtn, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
                val d = resources.displayMetrics.density
                addView(LinearLayout(this@MainActivity).apply {
                    gravity = Gravity.CENTER_VERTICAL
                    addView(lightBox, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
                    addView(capsBtn, LinearLayout.LayoutParams((40 * d).toInt(), (40 * d).toInt()))
                }, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
            })
            addView(LinearLayout(this@MainActivity).apply {
                gravity = Gravity.CENTER_VERTICAL
                addView(Button(this@MainActivity).apply {
                    text = "Монитор"
                    setOnClickListener {
                        // This phone becomes a preview monitor of another one (the mode is remembered)
                        prefs.edit().putString("mode", "monitor").apply()
                        startActivity(Intent(this@MainActivity, MonitorActivity::class.java))
                        finish()
                    }
                })
                addView(hint, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f).apply { leftMargin = 12 })
            })
        }
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(32, 32, 32, 32)
            addView(controls)
            // Preview on the left, two short vertical sliders (focus, exposure; each with "авто" above) on the right.
            previewRow = LinearLayout(this@MainActivity).apply {
                gravity = Gravity.CENTER_HORIZONTAL
                addView(texture, LinearLayout.LayoutParams(0, 0))
                val d = resources.displayMetrics.density
                sliderCol = LinearLayout(this@MainActivity).apply { orientation = LinearLayout.VERTICAL }
                for ((lab, box, bar) in listOf<Triple<TextView, CheckBox, SeekBar>>(Triple(expLabel, aeBox, expBar), Triple(focusLabel, afBox, focusBar)))
                    sliderCol.addView(LinearLayout(this@MainActivity).apply {
                        orientation = LinearLayout.VERTICAL
                        gravity = Gravity.CENTER_HORIZONTAL
                        addView(lab, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
                        addView(TextView(this@MainActivity).apply { text = "авто"; textSize = 10f; gravity = Gravity.CENTER_HORIZONTAL; autoLabels.add(this) },
                            LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
                        addView(box, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT))
                        addView(VBar(this@MainActivity, bar), LinearLayout.LayoutParams(MATCH_PARENT, 0, 1f))
                    }, LinearLayout.LayoutParams(MATCH_PARENT, 0, 1f))
                addView(sliderCol, LinearLayout.LayoutParams((56 * d).toInt(), 0))
            }
            addView(previewRow, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT).apply { topMargin = 24 })
        }
        root.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ -> layoutPreview() }
        origBackground = window.decorView.background
        setContentView(ScrollView(this).apply { addView(root) })

        selectSaved()
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 2)
        handleAuto(intent)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        if (redirected) return
        handleAuto(intent)
    }

    override fun onResume() {
        super.onResume()
        if (redirected) return
        resumed = true
        orientation.enable()
        StreamService.statusListener = { s -> status.text = s; updateUi(); syncPreview() }
        status.text = StreamService.lastStatus
        updateUi()
        syncPreview()
    }

    override fun onPause() {
        super.onPause()
        if (redirected) return
        resumed = false
        orientation.disable()
        StreamService.statusListener = null
        detachPreview()  // the stream goes on in the service, without the preview
    }

    // ---- settings ----

    private fun loadCameras(): List<Cam> {
        val cm = getSystemService(Context.CAMERA_SERVICE) as CameraManager
        val enc = MediaCodecList(MediaCodecList.REGULAR_CODECS).findEncoderForFormat(
            MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, 1280, 720))
        val v = enc?.let { name ->
            MediaCodec.createByCodecName(name).let { c ->
                try { c.codecInfo.getCapabilitiesForType(MediaFormat.MIMETYPE_VIDEO_AVC).videoCapabilities } finally { c.release() }
            }
        }
        return cm.cameraIdList.map { id ->
            val ch = cm.getCameraCharacteristics(id)
            val facing = when (ch.get(CameraCharacteristics.LENS_FACING)) {
                CameraMetadata.LENS_FACING_FRONT -> "фронтальная"
                CameraMetadata.LENS_FACING_EXTERNAL -> "внешняя"
                else -> "основная"
            }
            val focal = ch.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS)?.firstOrNull()
            val kind = if (ch.physicalCameraIds.isNotEmpty()) "авто" else "%.1f мм".format(focal ?: 0f)
            val sizes = ch.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP)
                ?.getOutputSizes(MediaCodec::class.java).orEmpty()
                .filter { it.width >= 1280 && it.width * 9 == it.height * 16 && (v?.isSizeSupported(it.width, it.height) ?: true) }
                .distinct()
                .sortedBy { it.width }
            val ranges = ch.get(CameraCharacteristics.CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES).orEmpty()
            val fps = ranges.filter { it.lower == it.upper && it.upper <= 60 }.maxOfOrNull { it.upper }
                ?: ranges.maxOfOrNull { it.upper } ?: 30
            val modes = sizes.flatMap { sz ->
                val fast = FAST_FPS.takeIf {
                    fps < it && CameraStreamer.highSpeedFps(ch, sz.width, sz.height, it) > 0 &&
                        (v?.areSizeAndRateSupported(sz.width, sz.height, it.toDouble()) ?: true)
                }
                listOfNotNull(fast?.let { Mode(sz, it) }, Mode(sz, fps))
            }
            Cam(id, "$id · $facing, $kind", modes, ch.get(CameraCharacteristics.SENSOR_ORIENTATION) ?: 0,
                ch.get(CameraCharacteristics.LENS_FACING) == CameraMetadata.LENS_FACING_FRONT,
                (ch.get(CameraCharacteristics.LENS_INFO_MINIMUM_FOCUS_DISTANCE) ?: 0f) > 0f,
                ch.get(CameraCharacteristics.SENSOR_INFO_EXPOSURE_TIME_RANGE) != null && ch.get(CameraCharacteristics.SENSOR_INFO_SENSITIVITY_RANGE) != null)
        }.filter { it.modes.isNotEmpty() } +
            // Screen: always a 16:9 canvas, the phone screen is fitted into it (black bars), any rotation.
            Cam(StreamService.SOURCE_SCREEN, "Экран телефона",
                listOf(Size(1280, 720), Size(1920, 1080)).filter { v?.isSizeSupported(it.width, it.height) ?: true }.map { Mode(it, 60) })
    }

    private fun selectSaved() {
        val i = cams.indexOfFirst { it.id == prefs.getString("camera", null) }
        if (i >= 0) camSpin.setSelection(i)
        fillSizes()
    }

    private fun fillSizes() {
        val cam = camSpin.selectedItem as? Cam ?: return
        sizeSpin.adapter = TintAdapter(cam.modes.map { "${it.size.width}×${it.size.height} · ${it.fps} fps" })
        val same = prefs.getString("camera", null) == cam.id
        val savedW = if (same) prefs.getInt("width", 1920) else 1920
        val def = findMode(cam, savedW, if (same) prefs.getInt("fps", 0) else 0)
        if (def != null) sizeSpin.setSelection(cam.modes.indexOf(def))
    }

    /** The mode of [cam] with width [w] (height [h] if given) and frame rate [fps]; 0 or no such rate - the fastest one. */
    private fun findMode(cam: Cam, w: Int, fps: Int, h: Int = 0): Mode? {
        val same = cam.modes.filter { it.size.width == w && (h == 0 || it.size.height == h) }
        return same.firstOrNull { it.fps == fps } ?: same.maxByOrNull { it.fps }
    }

    // ---- start / stop ----

    private fun toggle() {
        if (StreamService.instance != null) { StreamService.stop(this); return }
        val cam = camSpin.selectedItem as? Cam ?: return
        val mode = cam.modes.getOrNull(sizeSpin.selectedItemPosition) ?: return
        startStream(cam, mode)
    }

    private fun handleAuto(i: Intent?) {
        if (i?.getBooleanExtra("autostart", false) != true) return
        i.removeExtra("autostart")
        android.util.Log.i("WebCam", "autostart camera=${i.getStringExtra("camera")} ${i.getIntExtra("width", 0)}x${i.getIntExtra("height", 0)}")
        val cam = cams.firstOrNull { it.id == (i.getStringExtra("camera") ?: prefs.getString("camera", "0")) } ?: cams.firstOrNull() ?: return
        val w = i.getIntExtra("width", prefs.getInt("width", 1920))
        val h = i.getIntExtra("height", prefs.getInt("height", 1080))
        val fps = i.getIntExtra("fps", if (prefs.getString("camera", null) == cam.id) prefs.getInt("fps", 0) else 0)
        val mode = findMode(cam, w, fps, h) ?: findMode(cam, 1920, fps) ?: cam.modes.last()
        pendingAuto = null
        val vertical = i.getBooleanExtra("vertical", false)
        // Restarting a running stream: let the service finish stopping first, or its onDestroy kills the new stream.
        val wasRunning = StreamService.instance != null
        if (wasRunning) StreamService.stop(this)
        status.postDelayed({ startStream(cam, mode, vertical) }, if (wasRunning) 700L else 0L)
    }

    private fun startStream(cam: Cam, mode: Mode, vertical: Boolean = false) {
        val size = mode.size
        // Show the started source and mode in the lists (autostart may pick other ones than selected).
        camSpin.setSelection(cams.indexOf(cam))
        prefs.edit().putString("camera", cam.id).putInt("width", size.width).putInt("height", size.height).putInt("fps", mode.fps).apply()
        fillSizes()
        updateUi()
        if (cam.isScreen) {
            // The consent dialog has to be shown for every start of the screen capture.
            pendingScreen = mode
            startActivityForResult(getSystemService(MediaProjectionManager::class.java).createScreenCaptureIntent(), 3)
            return
        }
        if (checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            pendingAuto = Intent().putExtra("vertical", vertical).putExtra("camera", cam.id).putExtra("width", size.width).putExtra("height", size.height)
                .putExtra("fps", mode.fps)
            requestPermissions(arrayOf(Manifest.permission.CAMERA), 1)
            return
        }
        android.util.Log.i("WebCam", "start camera=${cam.id} ${size.width}x${size.height} ${mode.fps} fps")
        StreamService.start(this, StreamService.Params(cam.id, size.width, size.height, mode.fps,
            StreamService.defaultBitrate(size.width, size.height, mode.fps), vertical))
        status.text = "Запуск…"
    }

    @Deprecated("framework Activity API")
    override fun onActivityResult(code: Int, result: Int, data: Intent?) {
        if (code != 3) return
        val mode = pendingScreen ?: return
        val size = mode.size
        pendingScreen = null
        val cam = cams.first { it.isScreen }
        if (result != RESULT_OK || data == null) { status.text = "Захват экрана не разрешён"; return }
        android.util.Log.i("WebCam", "start screen ${size.width}x${size.height}")
        StreamService.start(this, StreamService.Params(cam.id, size.width, size.height, mode.fps,
            StreamService.defaultBitrate(size.width, size.height, mode.fps)), result, data)
        status.text = "Запуск…"
    }

    override fun onRequestPermissionsResult(code: Int, perms: Array<out String>, results: IntArray) {
        if (code != 1) return
        if (results.firstOrNull() == PackageManager.PERMISSION_GRANTED) {
            pendingAuto?.let { handleAuto(it.putExtra("autostart", true)) }
        } else status.text = "Нет разрешения на камеру"
    }

    /**
     * Front camera + "Свет": the window background turns bright white (the screen lights the face), the controls block
     * and the preview stay as they are (the block gets its own dark background to stay readable). Max brightness, no sleep.
     */
    private fun syncLight() {
        val id = StreamService.instance?.params?.cameraId
        val white = resumed && lightBox.isChecked && cams.firstOrNull { it.id == id }?.front == true
        window.setBackgroundDrawable(if (white) android.graphics.drawable.ColorDrawable(0xFFFFFFFF.toInt()) else origBackground)
        window.attributes = window.attributes.apply { screenBrightness = if (white) 1f else android.view.WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE }
        if (white) window.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        else window.clearFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (white != whiteMode) {
            whiteMode = white
            val c = textColors()
            for (t in listOf<TextView>(status, previewBox, mirrorBox, wifiBox, lightBox, wifiInfo, hint, focusLabel, expLabel, afBox, aeBox) + autoLabels) t.setTextColor(c)
            for (sp in listOf(camSpin, sizeSpin)) (sp.selectedView as? TextView)?.setTextColor(c.defaultColor)
            val box = if (white) android.content.res.ColorStateList(
                arrayOf(intArrayOf(-android.R.attr.state_enabled), intArrayOf()), intArrayOf(0x66263238, 0xFF263238.toInt())) else null
            for (cb in listOf(previewBox, mirrorBox, wifiBox, lightBox, afBox, aeBox)) cb.buttonTintList = box
        }
    }

    /** Focus/exposure rows: a slider is live only in the fixed mode; no manual control on this camera - the row is dimmed. */
    private fun syncManual() {
        val cam = camSpin.selectedItem as? Cam
        val f = cam?.canFocus == true; val e = cam?.canExpose == true
        afBox.isEnabled = f; focusBar.isEnabled = f && !afBox.isChecked
        aeBox.isEnabled = e; expBar.isEnabled = e && !aeBox.isChecked
        for (v in listOf<View>(focusLabel, afBox, focusBar, autoLabels[1])) v.alpha = if (f) 1f else 0.4f
        for (v in listOf<View>(expLabel, aeBox, expBar, autoLabels[0])) v.alpha = if (e) 1f else 0.4f
        focusBar.alpha = if (f && !afBox.isChecked) 1f else 0.5f; expBar.alpha = if (e && !aeBox.isChecked) 1f else 0.5f
    }

    private val autoLabels = mutableListOf<TextView>()

    /** A short vertical slider: a SeekBar turned by 270° (top = more), as long as this view is tall. */
    private class VBar(ctx: Context, val bar: SeekBar) : FrameLayout(ctx) {
        init { addView(bar, LayoutParams(0, WRAP_CONTENT, Gravity.CENTER)); bar.rotation = 270f }
        override fun onSizeChanged(w: Int, h: Int, ow: Int, oh: Int) {
            super.onSizeChanged(w, h, ow, oh)
            val lp = bar.layoutParams
            if (lp.width != h) { lp.width = h; bar.post { bar.layoutParams = lp } }
        }
    }

    private var whiteMode = false
    /** Text on the white background is black, on the theme's dark one it is the theme's light grey; dimmed when disabled. */
    private fun textColors(): android.content.res.ColorStateList {
        val main = if (whiteMode) 0xFF000000.toInt() else 0xFFE6E6E6.toInt()
        return android.content.res.ColorStateList(
            arrayOf(intArrayOf(-android.R.attr.state_enabled), intArrayOf()), intArrayOf(main and 0x00FFFFFF or 0x66000000, main))
    }

    private inner class TintAdapter<T>(items: List<T>) : ArrayAdapter<T>(this, android.R.layout.simple_spinner_dropdown_item, items) {
        override fun getView(position: Int, convertView: View?, parent: android.view.ViewGroup): View =
            super.getView(position, convertView, parent).also {
                (it as? TextView)?.apply { setTextColor(textColors().defaultColor); textSize = 13f; setPadding(paddingLeft, 4, paddingRight, 4); minHeight = 0; minimumHeight = 0 }
            }
        override fun getDropDownView(position: Int, convertView: View?, parent: android.view.ViewGroup): View =
            super.getDropDownView(position, convertView, parent)  // the popup has the theme's own background
    }

    private fun updateUi() {
        syncLight()
        val on = StreamService.instance != null
        startBtn.text = if (on) "Стоп" else "Старт"
        camSpin.isEnabled = !on; sizeSpin.isEnabled = !on
        camSpin.alpha = if (on) 0.45f else 1f; sizeSpin.alpha = camSpin.alpha  // disabled look
        wifiBox.isEnabled = !on
        // Invisible, not gone: the row keeps its height, so the layout does not jump.
        val wifi = wifiBox.isChecked
        newPinBtn.visibility = if (wifi) View.VISIBLE else View.INVISIBLE
        wifiInfo.visibility = if (wifi) View.VISIBLE else View.INVISIBLE
        wifiInfo.text = if (!wifi) "\n" else {
            val ip = WifiConfig.addresses().firstOrNull()
            (if (ip == null) "Нет адреса Wi-Fi" else "$ip:${Protocol.PORT}") + "\nPIN ${WifiConfig.pin(this)}" + if (on) "" else " (при старте)"
        }
        syncManual()
        val screen = (camSpin.selectedItem as? Cam)?.isScreen == true
        previewBox.isEnabled = !screen
        previewRow.visibility = if (screen) View.GONE else View.VISIBLE
    }

    // ---- preview ----

    /** Attach the preview to the running stream if wanted and possible, otherwise detach it. */
    private fun syncPreview() {
        val svc = StreamService.instance
        val p = svc?.params
        val cam = cams.firstOrNull { it.id == p?.cameraId }
        if (!resumed || svc == null || p == null || cam == null || cam.isScreen || !previewBox.isChecked || !texture.isAvailable) {
            detachPreview(); return
        }
        if (previewOwner === svc && previewSurface != null) return
        detachPreview()
        val st = texture.surfaceTexture ?: return
        val s = Surface(st)
        previewSurface = s
        previewOwner = svc
        svc.setPreviewMirror(mirrorBox.isChecked)
        svc.setPreview(s)
    }

    /** Fixed portrait layout: the square controls block on top turns with the phone, the 9:16 preview below stays still. */
    private fun layoutPreview() {
        val avail = (previewRow.parent as View).width - 64
        if (avail <= 0) return
        val screenH = resources.displayMetrics.heightPixels
        val side = minOf(avail, screenH * 33 / 100)
        val vis = android.graphics.Rect().also { window.decorView.getWindowVisibleDisplayFrame(it) }
        // all the room under the controls block (the title bar is gone), 9:16 at most
        val h0 = minOf(avail * 16 / 9, (vis.height() - 64 - side - 24).coerceAtLeast(screenH * 3 / 10))
        val sliders = (56 * resources.displayMetrics.density).toInt()       // the slider column to the right of the preview
        val w = minOf(h0 * 9 / 16, avail - sliders)
        val h = w * 16 / 9
        val clp = controls.layoutParams as LinearLayout.LayoutParams
        if (clp.width != side || clp.height != side) {
            clp.width = side; clp.height = side; clp.gravity = Gravity.CENTER_HORIZONTAL
            controls.post { controls.layoutParams = clp }
        }
        val slp = sliderCol.layoutParams
        if (slp.height != h) { slp.height = h; sliderCol.post { sliderCol.layoutParams = slp } }
        val lp = texture.layoutParams as LinearLayout.LayoutParams
        if (lp.width != w || lp.height != h) {
            lp.width = w; lp.height = h; lp.gravity = Gravity.TOP
            texture.post { texture.layoutParams = lp }
        }
    }

    /** Phone position in 90° steps with hysteresis; the controls block is turned back so its text stays upright. */
    private val orientation by lazy {
        object : OrientationEventListener(this, SensorManager.SENSOR_DELAY_UI) {
            override fun onOrientationChanged(o: Int) {
                if (o == ORIENTATION_UNKNOWN) return
                if (Math.abs(((o - devRot + 540) % 360) - 180) < 60) return  // still within 60° of the current position
                devRot = (o + 45) / 90 * 90 % 360
                val d = (((-devRot - controlsRot) % 360 + 540) % 360) - 180
                controlsRot += d
                controls.animate().rotation(controlsRot).setDuration(250).start()
            }
        }
    }

    private fun detachPreview() {
        val s = previewSurface ?: return
        if (StreamService.instance === previewOwner) previewOwner?.setPreview(null)
        s.release()
        previewSurface = null
        previewOwner = null
    }

    private fun showCaps() {
        val tv = TextView(this).apply { setPadding(40, 24, 40, 24); textSize = 12f; setTextIsSelectable(true); text = CapsReport.build(this@MainActivity) }
        AlertDialog.Builder(this).setView(ScrollView(this).apply { addView(tv) }).setPositiveButton("OK", null).show()
    }
}

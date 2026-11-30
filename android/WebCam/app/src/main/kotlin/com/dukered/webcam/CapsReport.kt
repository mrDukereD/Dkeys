package com.dukered.webcam

import android.annotation.TargetApi
import android.content.Context
import android.graphics.SurfaceTexture
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraManager
import android.hardware.camera2.CameraMetadata
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.media.MediaFormat
import android.os.Build

/** Text report of what this phone can stream: cameras (sizes, fps, stabilization) and H.264 encoders. */
@TargetApi(Build.VERSION_CODES.Q)
object CapsReport {

    fun build(ctx: Context): String = buildString {
        appendLine("WebCam ${ctx.packageManager.getPackageInfo(ctx.packageName, 0).versionName}")
        appendLine("${Build.MANUFACTURER} ${Build.MODEL}, Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})")
        appendLine()
        appendCameras(ctx)
        appendLine()
        appendEncoders()
    }

    private fun StringBuilder.appendCameras(ctx: Context) {
        val cm = ctx.getSystemService(Context.CAMERA_SERVICE) as CameraManager
        val ids = cm.cameraIdList
        appendLine("Камеры: ${ids.size}")
        for (id in ids) {
            val ch = cm.getCameraCharacteristics(id)
            val facing = when (ch.get(CameraCharacteristics.LENS_FACING)) {
                CameraMetadata.LENS_FACING_BACK -> "основная"
                CameraMetadata.LENS_FACING_FRONT -> "фронтальная"
                CameraMetadata.LENS_FACING_EXTERNAL -> "внешняя"
                else -> "?"
            }
            val focal = ch.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS)?.joinToString { "%.1f".format(it) }
            val orient = ch.get(CameraCharacteristics.SENSOR_ORIENTATION)
            appendLine("• id $id — $facing, фокус $focal мм, поворот сенсора $orient°")
            val phys = ch.physicalCameraIds
            if (phys.isNotEmpty()) appendLine("   физические: ${phys.joinToString()}")
            val sizes = ch.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP)
                ?.getOutputSizes(SurfaceTexture::class.java)
                ?.filter { it.width >= 1280 }
                ?.sortedByDescending { it.width * it.height }
                ?.take(8)
            appendLine("   размеры: ${sizes?.joinToString { "${it.width}×${it.height}" }}")
            val fps = ch.get(CameraCharacteristics.CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES)
            appendLine("   fps: ${fps?.joinToString { "${it.lower}-${it.upper}" }}")
            val stab = ch.get(CameraCharacteristics.CONTROL_AVAILABLE_VIDEO_STABILIZATION_MODES)
            appendLine("   стабилизация: ${stab?.joinToString()}")
        }
    }

    private fun StringBuilder.appendEncoders() {
        appendLine("Кодировщики H.264:")
        for (info in MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos) {
            if (!info.isEncoder || MediaFormat.MIMETYPE_VIDEO_AVC !in info.supportedTypes) continue
            val hw = if (info.isHardwareAccelerated) "аппаратный" else "программный"
            val caps = info.getCapabilitiesForType(MediaFormat.MIMETYPE_VIDEO_AVC)
            val v = caps.videoCapabilities
            val modes = listOf(1920 to 1080, 3840 to 2160).joinToString { (w, h) ->
                val f = if (v.isSizeSupported(w, h)) "до ${v.getSupportedFrameRatesFor(w, h).upper.toInt()} fps" else "нет"
                "${h}p: $f"
            }
            val cbr = caps.encoderCapabilities.isBitrateModeSupported(MediaCodecInfo.EncoderCapabilities.BITRATE_MODE_CBR)
            appendLine("• ${info.name} — $hw, до ${v.supportedWidths.upper}×${v.supportedHeights.upper}, " +
                "битрейт до ${v.bitrateRange.upper / 1_000_000} Мбит/с, CBR ${if (cbr) "да" else "нет"}")
            appendLine("   $modes")
        }
    }
}

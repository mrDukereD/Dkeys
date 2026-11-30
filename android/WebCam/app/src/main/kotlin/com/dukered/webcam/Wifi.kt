package com.dukered.webcam

import android.content.Context
import android.os.Build
import android.provider.Settings
import java.io.IOException
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.Inet4Address
import java.net.NetworkInterface
import java.security.SecureRandom
import kotlin.concurrent.thread

/** Wi-Fi mode settings (checkbox and PIN, kept in the app preferences) and helpers. */
object WifiConfig {
    private fun prefs(ctx: Context) = ctx.getSharedPreferences("settings", Context.MODE_PRIVATE)

    fun enabled(ctx: Context) = prefs(ctx).getBoolean("wifi", false)
    fun setEnabled(ctx: Context, on: Boolean) { prefs(ctx).edit().putBoolean("wifi", on).apply() }

    /** The PIN is made on first use and stays until "new PIN". */
    fun pin(ctx: Context): String =
        prefs(ctx).getString("pin", null) ?: newPin(ctx)

    fun newPin(ctx: Context): String {
        val p = "%06d".format(SecureRandom().nextInt(1_000_000))
        prefs(ctx).edit().putString("pin", p).apply()
        return p
    }

    /** IPv4 addresses of the phone, Wi-Fi interfaces first. */
    fun addresses(): List<String> = try {
        NetworkInterface.getNetworkInterfaces().toList().filter { it.isUp && !it.isLoopback }
            .sortedBy { if (it.name.startsWith("wlan")) 0 else 1 }
            .flatMap { ni -> ni.inetAddresses.toList().filterIsInstance<Inet4Address>().filter { !it.isLoopbackAddress }.map { it.hostAddress!! } }
    } catch (_: Exception) { emptyList() }

    fun deviceName(ctx: Context): String =
        Settings.Global.getString(ctx.contentResolver, "device_name")?.takeIf { it.isNotBlank() }
            ?: "${Build.MANUFACTURER} ${Build.MODEL}"
}

/**
 * Answers the broadcast `WCAM?` on UDP [Protocol.DISCOVERY_PORT] with `WCAM!` + TCP port (2 bytes, big-endian)
 * + device name (UTF-8). It never tells the PIN. Alive only while Wi-Fi mode is on.
 */
class Discovery(private val name: String, private val tcpPort: Int, private val monitorPort: Int) {
    private val sock = DatagramSocket(null).apply {
        reuseAddress = true
        broadcast = true
        bind(java.net.InetSocketAddress(Protocol.DISCOVERY_PORT))
    }

    init {
        thread(name = "wc-discovery", isDaemon = true) {
            val buf = ByteArray(64)
            while (!sock.isClosed) {
                val p = DatagramPacket(buf, buf.size)
                try { sock.receive(p) } catch (_: IOException) { break }
                // `WCAM?` (PC, unchanged) -> `WCAM!` + port of 28700; `WCAM-M?` (monitor) -> `WCAM-M!` + port of 28703
                val q = String(p.data, 0, minOf(p.length, 7), Charsets.US_ASCII)
                val mon = q == "WCAM-M?"
                if (mon || (p.length >= 5 && q.startsWith("WCAM?"))) {
                    val n = name.toByteArray(Charsets.UTF_8).let { if (it.size > 100) it.copyOf(100) else it }
                    val port = if (mon) monitorPort else tcpPort
                    val r = (if (mon) "WCAM-M!" else "WCAM!").toByteArray(Charsets.US_ASCII) + byteArrayOf((port shr 8).toByte(), port.toByte()) + n
                    try { sock.send(DatagramPacket(r, r.size, p.address, p.port)) } catch (_: IOException) {}
                }
            }
        }
    }

    fun close() { sock.close() }
}

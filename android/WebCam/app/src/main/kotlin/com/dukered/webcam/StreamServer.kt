package com.dukered.webcam

import java.io.IOException
import java.io.OutputStream
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.nio.ByteBuffer
import java.security.MessageDigest
import java.security.SecureRandom
import javax.crypto.Mac
import javax.crypto.spec.SecretKeySpec
import kotlin.concurrent.thread

/** Constants of the wire protocol, see docs/protocol.md. */
object Protocol {
    const val PORT = 28700       // framed protocol (DKeys)
    const val RAW_PORT = 28701   // raw Annex-B H.264 (ffplay), loopback only
    const val DISCOVERY_PORT = 28702  // UDP, only while Wi-Fi is on
    const val MONITOR_PORT = 28703    // second phone as a preview monitor, only while Wi-Fi is on, always with PIN
    const val VERSION = 2        // session header version for loopback (USB) clients
    const val VERSION_WIFI = 3   // ... for clients that passed the PIN check
    const val CODEC_H264 = 1
    const val SESSION_HEADER = 24
    const val PACKET_HEADER = 16
    const val FLAG_CONFIG = 1
    const val FLAG_KEY = 2
    const val CMD_KEYFRAME = 0x01
    const val CMD_CANVAS_HORIZONTAL = 0x02
    const val CMD_CANVAS_VERTICAL = 0x03
    const val CMD_COMPRESS = 0x20    // monitor port only: send the half-size stream
    const val CMD_FULL = 0x21        // monitor port only: send the same stream as the PC (default)

    fun sessionHeader(width: Int, height: Int, fps: Int, rotation: Int): ByteArray =
        ByteBuffer.allocate(SESSION_HEADER).apply {
            put("WCAM".toByteArray(Charsets.US_ASCII))
            putShort(VERSION.toShort()); putShort(CODEC_H264.toShort())
            putInt(width); putInt(height); putInt(fps); putInt(rotation)
        }.array()

    fun putPacketHeader(buf: ByteArray, at: Int, ptsUs: Long, flags: Int, len: Int) {
        ByteBuffer.wrap(buf, at, PACKET_HEADER).putLong(ptsUs).putInt(flags).putInt(len)
    }

    fun hmac(pin: String, nonce: ByteArray): ByteArray =
        Mac.getInstance("HmacSHA256").run {
            init(SecretKeySpec(pin.toByteArray(Charsets.US_ASCII), "HmacSHA256"))
            doFinal(nonce)
        }
}

/**
 * PIN check state shared by every server that asks for a PIN (28700 over Wi-Fi and the monitor port 28703): one check at a
 * time, a wrong answer costs 1 s, 5 wrong in a row lock all of them for 60 s, so guessing is at most 1 try per second
 * whichever port is used.
 */
class PinGuard {
    private val lock = Any()
    private var failures = 0
    private var busy = false
    private var lockedUntil = 0L

    /** Start a check; false = locked or another check is running (the connection is closed at once). */
    fun enter(): Boolean = synchronized(lock) {
        if (System.currentTimeMillis() < lockedUntil || busy) false else { busy = true; true }
    }

    fun leave() { synchronized(lock) { busy = false } }

    /** null = the lock came on while the client answered; true = right (counter reset); false = wrong (counted). */
    fun judge(pin: String, ans: ByteArray, nonce: ByteArray): Boolean? = synchronized(lock) {
        if (System.currentTimeMillis() < lockedUntil) return null
        val ok = MessageDigest.isEqual(ans, Protocol.hmac(pin, nonce))
        if (ok) failures = 0
        else if (++failures >= 5) { lockedUntil = System.currentTimeMillis() + 60_000; failures = 0 }
        ok
    }
}

/**
 * TCP server, one client at a time: a new client replaces the old one. [framed] = protocol of docs/protocol.md,
 * otherwise raw Annex-B for ffplay. A new client gets SPS/PPS first and then starts from a key frame.
 *
 * Without [pin] it listens on the phone's localhost only (the PC reaches it through `adb forward`).
 * With [pin] (Wi-Fi on) it listens on all addresses; a client that is not on loopback must first answer the
 * `WAUT` challenge with HMAC-SHA256(PIN, nonce), and its frames go through a bounded queue (see [AsyncClient]).
 */
class StreamServer(
    port: Int,
    private val framed: Boolean,
    private val sessionHeader: ByteArray,
    private val onKeyRequest: () -> Unit,
    /** PC asked for a canvas: true = vertical 9:16. Called on the reader thread. */
    private val onCanvas: (Boolean) -> Unit = {},
    private val pin: String? = null,
    /** A client attached (accept/auth thread): the service wakes the source if it sleeps. */
    private val onConnect: () -> Unit = {},
    private val guard: PinGuard = PinGuard(),
    /**
     * Monitor role (port 28703): always PIN, Wi-Fi only, commands 0x01/0x20/0x21 only. The client takes either the full
     * stream (the PC's frames) or the half-size one ([headerSmall], a second encoder): see `small` in [send].
     */
    val isMonitor: Boolean = false,
    private val headerSmall: ByteArray? = null,
    /** The monitor's wish for the half-size encoder may have changed (attach, mode, drop): only posts, never blocks. */
    private val onMonitorChange: () -> Unit = {},
) {
    private val server = ServerSocket(port, 4, if (pin != null) null else InetAddress.getByName("127.0.0.1"))
    private val lock = Any()
    private var client: Socket? = null
    private var out: OutputStream? = null
    private var async: AsyncClient? = null
    private var needKey = false
    @Volatile private var closed = false
    private var failures = 0
    // monitor: the mode (full / half-size) is known after the client's first 0x20/0x21 (or after 1 s)
    private var modeSet = false
    private var asked = false
    private var compressed = false
    private var fallback = false

    /** SPS/PPS from the encoder (BUFFER_FLAG_CODEC_CONFIG). */
    @Volatile var config: ByteArray? = null
    /** SPS/PPS of the half-size encoder (monitor). */
    @Volatile var configSmall: ByteArray? = null

    /** Monitor is attached and wants the half-size stream. */
    val wantsSmall: Boolean get() = synchronized(lock) { client != null && modeSet && compressed }
    val monitorCompressed: Boolean get() = synchronized(lock) { compressed }
    /** The monitor asked for the half-size stream but the phone could not make it: it gets the full one. */
    val compressUnavailable: Boolean get() = synchronized(lock) { fallback }

    val connected: Boolean get() = synchronized(lock) { client != null }
    /** The current client is not on loopback (Wi-Fi). */
    val viaWifi: Boolean get() = synchronized(lock) { async != null }

    init {
        thread(name = "wc-accept-$port", isDaemon = true) {
            while (!closed) {
                val s = try { server.accept() } catch (e: IOException) { break }
                try {
                    s.tcpNoDelay = true
                    if (!isMonitor && (s.inetAddress.isLoopbackAddress || pin == null)) attach(s, false)
                    else thread(name = "wc-auth", isDaemon = true) { authenticate(s) }
                } catch (_: IOException) { try { s.close() } catch (_: IOException) {} }
            }
        }
    }

    /**
     * Wi-Fi client: challenge, check, then it becomes the client. The state is in [guard] (shared with the other port): one
     * check at a time (a second connection during a check is closed at once), a wrong answer is counted and costs 1 s,
     * 5 in a row lock Wi-Fi for 60 s: guessing the PIN is at most 1 try per second, and parallel connections do not help.
     */
    private fun authenticate(s: Socket) {
        var mine = false
        try {
            if (!guard.enter()) { s.close(); return }
            mine = true
            s.soTimeout = 5000
            val nonce = ByteArray(16).also { SecureRandom().nextBytes(it) }
            s.getOutputStream().apply { write("WAUT".toByteArray(Charsets.US_ASCII) + nonce); flush() }
            val ans = ByteArray(32)
            var n = 0
            val inp = s.getInputStream()
            while (n < 32) { val r = inp.read(ans, n, 32 - n); if (r < 0) break; n += r }
            if (n < 32) { s.close(); return }
            val ok = guard.judge(pin!!, ans, nonce)
            if (ok == null) { s.close(); return }
            if (!ok) { try { Thread.sleep(1000) } catch (_: InterruptedException) {}; s.close(); return }
            s.soTimeout = 0
            attach(s, true)
        } catch (_: Exception) {
            try { s.close() } catch (_: IOException) {}
        } finally {
            if (mine) guard.leave()
        }
    }

    private fun attach(s: Socket, wifi: Boolean) {
        synchronized(lock) {
            dropClient()
            client = s
            needKey = true
            modeSet = !isMonitor; asked = false; compressed = false; fallback = false
            if (wifi) {
                s.sendBufferSize = 64 * 1024
                async = AsyncClient(s)
            } else out = s.getOutputStream()
        }
        if (framed) thread(name = "wc-cmd-$tag", isDaemon = true) { readCommands(s) }
        onConnect()
        if (isMonitor) {
            // The key frame is asked for when the mode is known; a client that sends no mode gets the full stream after 1 s.
            onMonitorChange()
            thread(name = "wc-mode", isDaemon = true) {
                try { Thread.sleep(1000) } catch (_: InterruptedException) {}
                val late = synchronized(lock) { if (client === s && !modeSet) { modeSet = true; true } else false }
                if (late) onKeyRequest()
            }
        } else onKeyRequest()
    }

    /** First or changed 0x20/0x21 of the monitor; a change after the stream began closes the connection (new header size). */
    private fun setMode(s: Socket, wantSmall: Boolean) {
        var drop = false
        synchronized(lock) {
            if (client !== s) return
            if (!modeSet) {
                modeSet = true; asked = wantSmall
                compressed = wantSmall && headerSmall != null
            } else if (wantSmall != asked) { dropClient(); drop = true }
        }
        if (drop) return
        onMonitorChange()
        onKeyRequest()
    }

    /** The half-size encoder could not be made: the monitor gets the full stream (its session header says so). */
    fun fallbackFull() {
        synchronized(lock) { if (client == null || !compressed) return; compressed = false; fallback = true; needKey = true }
        onKeyRequest()
    }

    private val tag = server.localPort

    private fun readCommands(s: Socket) {
        try {
            val inp = s.getInputStream()
            while (true) {
                val c = inp.read()
                if (c == -1) break
                if (isMonitor) {
                    when (c) {
                        Protocol.CMD_KEYFRAME -> onKeyRequest()
                        Protocol.CMD_COMPRESS -> setMode(s, true)
                        Protocol.CMD_FULL -> setMode(s, false)
                    }  // the canvas belongs to the PC: 0x02/0x03 are ignored here
                } else when (c) {
                    Protocol.CMD_KEYFRAME -> onKeyRequest()
                    Protocol.CMD_CANVAS_HORIZONTAL -> onCanvas(false)
                    Protocol.CMD_CANVAS_VERTICAL -> onCanvas(true)
                }
            }
        } catch (_: IOException) {}
        synchronized(lock) { if (client === s) dropClient() }
    }

    /**
     * Called from the encoder drain thread. The frame is buf[off, off+len); for the framed protocol the
     * caller leaves [Protocol.PACKET_HEADER] free bytes before [off], so header and data go out in one write.
     * Returns true if the frame went to a client.
     */
    fun send(buf: ByteArray, off: Int, len: Int, ptsUs: Long, key: Boolean, small: Boolean = false): Boolean = synchronized(lock) {
        if (isMonitor && (!modeSet || small != compressed)) return false  // the monitor takes one of the two streams
        val a = async
        if (a != null) return sendAsync(a, buf, off, len, ptsUs, key, small)
        val o = out ?: return false
        try {
            if (needKey) {
                if (!key) return false
                if (framed) o.write(sessionHeader)
                config?.let { c ->
                    if (framed) {
                        val p = ByteArray(Protocol.PACKET_HEADER + c.size)
                        Protocol.putPacketHeader(p, 0, 0, Protocol.FLAG_CONFIG, c.size)
                        c.copyInto(p, Protocol.PACKET_HEADER)
                        o.write(p)
                    } else o.write(c)
                }
                needKey = false
            }
            if (framed) {
                val h = off - Protocol.PACKET_HEADER
                Protocol.putPacketHeader(buf, h, ptsUs, if (key) Protocol.FLAG_KEY else 0, len)
                o.write(buf, h, len + Protocol.PACKET_HEADER)
            } else {
                o.write(buf, off, len)
            }
            true
        } catch (e: IOException) {
            dropClient()
            false
        }
    }

    private fun sendAsync(a: AsyncClient, buf: ByteArray, off: Int, len: Int, ptsUs: Long, key: Boolean, small: Boolean): Boolean {
        if (needKey) {
            if (!key) return false
            val h = (if (small) headerSmall!! else sessionHeader).copyOf().also { it[5] = Protocol.VERSION_WIFI.toByte() }
            val c = if (small) configSmall else config
            val cfg = if (c != null) ByteArray(Protocol.PACKET_HEADER + c.size).also {
                Protocol.putPacketHeader(it, 0, 0, Protocol.FLAG_CONFIG, c.size)
                c.copyInto(it, Protocol.PACKET_HEADER)
            } else ByteArray(0)
            a.preamble = h + cfg
            needKey = false
        }
        val hdr = off - Protocol.PACKET_HEADER
        Protocol.putPacketHeader(buf, hdr, ptsUs, if (key) Protocol.FLAG_KEY else 0, len)
        val r = a.offer(buf.copyOfRange(hdr, off + len), key)
        if (r == DROPPED) onKeyRequest()
        return r == SENT
    }

    /**
     * Writer thread of a Wi-Fi client with a bounded queue: when the link cannot keep up (queue longer than
     * [MAX_FRAMES]) the queue is thrown away and non-key frames are skipped until the next key frame, which is
     * requested at once — the picture freezes briefly instead of the delay growing.
     */
    private inner class AsyncClient(private val s: Socket) {
        private val q = java.util.ArrayDeque<ByteArray>()
        private var skipping = false
        private var dead = false
        @Volatile var preamble: ByteArray? = null

        init {
            thread(name = "wc-wifi-writer", isDaemon = true) {
                try {
                    val o = s.getOutputStream()
                    while (true) {
                        val f: ByteArray
                        synchronized(q) {
                            while (q.isEmpty() && !dead) (q as Object).wait()
                            if (dead) return@thread
                            f = q.poll()
                        }
                        o.write(f)
                    }
                } catch (_: Exception) {
                    synchronized(lock) { if (client === s) dropClient() }
                }
            }
        }

        /** Returns SENT, DROPPED (queue overflow or waiting for a key frame after one) or IDLE (nothing sent). */
        fun offer(frame: ByteArray, key: Boolean): Int = synchronized(q) {
            var res = SENT
            if (preamble != null) { q.addFirst(preamble!!); preamble = null }
            if (!skipping && q.size >= MAX_FRAMES) { q.clear(); skipping = true; res = DROPPED }
            if (skipping) {
                if (!key) return if (res == DROPPED) DROPPED else IDLE
                skipping = false
            }
            q.add(frame)
            (q as Object).notifyAll()
            SENT
        }

        fun kill() { synchronized(q) { dead = true; (q as Object).notifyAll() } }
    }

    private fun dropClient() {
        try { client?.close() } catch (_: IOException) {}
        async?.kill()
        client = null
        out = null
        async = null
        modeSet = !isMonitor
        if (isMonitor) onMonitorChange()
    }

    fun close() {
        closed = true
        try { server.close() } catch (_: IOException) {}
        synchronized(lock) { dropClient() }
    }

    private companion object {
        const val MAX_FRAMES = 10
        const val SENT = 0
        const val DROPPED = 1
        const val IDLE = 2
    }
}

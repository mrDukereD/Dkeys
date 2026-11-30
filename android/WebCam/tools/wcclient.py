"""Test client for the WebCam protocol v2/v3 (docs/protocol.md).

Usage: python wcclient.py [seconds] [out.h264] [--canvas h|v] [--host IP --pin 123456] [--find]
       [--port 28703] [--compress]
--canvas: send the canvas command (h = horizontal 16:9, v = vertical 9:16) right after connecting;
if the phone has to change the canvas it drops the connection and the client reconnects once.
--host/--pin: connect over Wi-Fi (protocol v3, PIN check); --find: UDP search for phones (and monitor ports), then exit.
--port 28703: the monitor port (phone A as seen by a monitor, PIN always required): sends 0x21 (full stream), with
--compress 0x20 (half-size stream, 960x540 / 540x960) and prints the size from the header; the canvas command is ignored there.
Without --host needs `adb forward tcp:28700 tcp:28700`. Prints the session header and per-second stats
(fps, Mbit/s, key frames, gaps), optionally saves the H.264 stream for ffprobe.
"""
import hashlib
import hmac
import socket
import struct
import sys
import time

PORT = 28700
MONITOR_PORT = 28703
COMPRESS = False


def read_exact(s, n):
    buf = bytearray()
    while len(buf) < n:
        chunk = s.recv(n - len(buf))
        if not chunk:
            raise EOFError("connection closed")
        buf += chunk
    return bytes(buf)


HOST = "127.0.0.1"
PIN = None


def find(wait=1.5):
    """UDP broadcast WCAM? and WCAM-M? on 28702; returns [(ip, port, name, monitor_port)]."""
    u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    u.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    u.settimeout(0.3)
    found = {}
    # limited broadcast goes out of one interface only (maybe a VPN): also send to each /24 subnet broadcast
    targets = {"255.255.255.255"}
    try:
        for ip in socket.gethostbyname_ex(socket.gethostname())[2]:
            targets.add(ip.rsplit(".", 1)[0] + ".255")
    except OSError:
        pass
    for t in targets:
        for q in (b"WCAM?", b"WCAM-M?"):
            try:
                u.sendto(q, (t, 28702))
            except OSError:
                pass
    t_end = time.time() + wait
    while time.time() < t_end:
        try:
            data, addr = u.recvfrom(256)
        except socket.timeout:
            continue
        if data[:5] == b"WCAM!" and len(data) >= 7:
            ip, _, name, mport = found.get(addr[0], (addr[0], 0, "", 0))
            found[addr[0]] = (ip, struct.unpack(">H", data[5:7])[0], data[7:].decode("utf-8", "replace"), mport)
        elif data[:7] == b"WCAM-M!" and len(data) >= 9:
            ip, port, name, _ = found.get(addr[0], (addr[0], 0, data[9:].decode("utf-8", "replace"), 0))
            found[addr[0]] = (ip, port, name, struct.unpack(">H", data[7:9])[0])
    return list(found.values())


def connect(canvas):
    s = socket.create_connection((HOST, PORT), timeout=5)
    monitor = PORT == MONITOR_PORT
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    if PIN is not None:
        try:
            magic = read_exact(s, 4)
        except EOFError:
            raise SystemExit("refused: Wi-Fi locked after wrong PINs (wait 60 s) or Wi-Fi mode is off")
        if magic != b"WAUT":
            raise SystemExit(f"no PIN challenge from the phone (got {magic!r}): is Wi-Fi on in the app? (use no --pin for USB)")
        nonce = read_exact(s, 16)
        s.sendall(hmac.new(PIN.encode("ascii"), nonce, hashlib.sha256).digest())
        if monitor:
            # the mode goes right after the answer: the phone sends nothing until it knows it
            s.sendall(b"\x20" if COMPRESS else b"\x21")
        s.settimeout(5)
        try:
            peek = s.recv(24, socket.MSG_PEEK)
        except (ConnectionError, socket.timeout):
            peek = b""
        if not peek:
            raise SystemExit("refused: wrong PIN")
    if canvas:
        s.sendall(b"\x03" if canvas == "v" else b"\x02")
    return s


def main():
    args = sys.argv[1:]
    canvas = None
    if "--canvas" in args:
        i = args.index("--canvas")
        canvas = args[i + 1]
        del args[i:i + 2]
    global HOST, PIN, PORT, COMPRESS
    if "--find" in args:
        for ip, port, name, mport in find():
            print(f"{ip}:{port}  {name}" + (f"  (monitor port {mport})" if mport else ""))
        return
    if "--port" in args:
        i = args.index("--port"); PORT = int(args[i + 1]); del args[i:i + 2]
    if "--compress" in args:
        args.remove("--compress"); COMPRESS = True
    if PORT == MONITOR_PORT and PIN is None and "--pin" not in args:
        raise SystemExit("the monitor port always needs --host IP --pin PIN")
    if "--host" in args:
        i = args.index("--host"); HOST = args[i + 1]; del args[i:i + 2]
    if "--pin" in args:
        i = args.index("--pin"); PIN = args[i + 1]; del args[i:i + 2]
    seconds = float(args[0]) if len(args) > 0 else 5
    out = open(args[1], "wb") if len(args) > 1 else None
    s = connect(canvas)
    for attempt in range(2):
        try:
            magic, ver, codec, w, h, fps, rot = struct.unpack(">4sHHIIII", read_exact(s, 24))
        except (EOFError, ConnectionError, socket.timeout):
            # the phone rebuilt the encoder for the new canvas and closed the connection: connect again
            print("connection closed (canvas changed?), reconnecting")
            s.close()
            time.sleep(2.5)
            s = connect(canvas)
            continue
        print(f"header: {magic!r} v{ver} codec={codec} {w}x{h} {fps} fps rot={rot}")
        assert magic == b"WCAM" and ver == (3 if PIN is not None else 2), "bad header"
        if canvas and PORT != MONITOR_PORT and (h > w) != (canvas == "v"):
            print("canvas not applied yet, reconnecting")
            s.close()
            time.sleep(2.5)
            s = connect(canvas)
            continue
        if PORT == MONITOR_PORT and COMPRESS and w * h > 1280 * 720 and not (w <= 960 or h <= 960):
            print("COMPRESS UNAVAILABLE: asked for the half-size stream, got the full one")
        break
    t_end = time.time() + seconds
    t0 = time.time()
    frames = keys = nbytes = 0
    last_pts = None
    max_gap = 0
    first = True
    sent_cmd = False
    while time.time() < t_end:
        pts, flags, size = struct.unpack(">QII", read_exact(s, 16))
        data = read_exact(s, size)
        if out:
            out.write(data)
        if first:
            print(f"first packet: flags={flags} size={size}" + (" (config)" if flags & 1 else ""))
            first = False
        if flags & 1:
            continue
        frames += 1
        nbytes += size
        if flags & 2:
            keys += 1
        if last_pts is not None:
            max_gap = max(max_gap, (pts - last_pts) / 1000)
        last_pts = pts
        if not sent_cmd and time.time() - t0 > 1.5:
            s.sendall(b"\x01")  # ask for a key frame: should show up as an extra key in the next second
            sent_cmd = True
        now = time.time()
        if now - t0 >= 1:
            print(f"{frames / (now - t0):5.1f} fps  {nbytes * 8 / (now - t0) / 1e6:5.1f} Mbit/s  keys={keys}  max gap {max_gap:.0f} ms")
            t0 = now
            frames = keys = nbytes = 0
            max_gap = 0
    s.close()
    if out:
        out.close()


if __name__ == "__main__":
    main()

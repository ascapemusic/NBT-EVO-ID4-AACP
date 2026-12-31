"""Host test of CarPlay by cable on iDrive 4: plays the iPhone on the USB port (carplay_fake_usb.c) against the real
nbt-carplay --usb and the real nbt-aad end of the link (carplay_link_host).

SPDX-License-Identifier: GPL-3.0-only

The whole way of the first connection: BMW's iPod handler holds the iPhone, the CarPlay request, the iPhone comes back under
another number, its CarPlay configuration, the multiplexor, "Trust" (asked three times), the TLS sessions with the pair
record's own certificates, iAP2, and AirPlay over the iPhone's USB network. The iPhone's end of that network is this PC's own
IPv6 (a tap interface), so nbt-carplay's network stack talks to another one. Then: unplugged, plugged in again, the iPhone
has forgotten the car, the session ends with the cable in, the session process is killed, and so is the service. At the end
with --sound: music and a call over the cable, both ways, and a car that refuses the sound.

  unshare -Urn python3 tests/test_carplay_cable.py NBT_CARPLAY LINK_HOST RAM_PREFIX FAKE_A2I_FOLDER
"""
import base64
import fcntl
import math
import os
import plistlib
import queue
import signal
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import traceback

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import carplay_test as ct
import test_carplay_wireless as w
from carplay_test import check, hkdf, Cipher2, Rtsp
from test_carplay_wireless import lines, params, prm, wait_line
from cryptography import x509
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import padding, rsa
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305

TAP = "iphone0"
CAR_MAC = bytes.fromhex("02a0b0c0d0e0")     # the one the iPhone's descriptors give the car


def eventually(what, f, t=10):
    end = time.time() + t
    while time.time() < end:
        if f():
            return check(what, True)
        time.sleep(0.05)
    check(what, False)


class Stream:
    """the iPhone's end of one connection through the multiplexor"""

    def __init__(self, phone, car_port, port, seq):
        self.phone, self.car_port, self.port = phone, car_port, port
        self.ack, self.seq, self.q, self.buf = seq, 5000, queue.Queue(), b""
        self.tls, self.lock = None, threading.RLock()       # carkit() reads while down() writes: one at a time

    def segment(self, flags, data=b""):
        self.phone.mux(6, struct.pack(">HHIIBBHHH", self.port, self.car_port, self.seq, self.ack, 0x50, flags, 512, 0, 0) + data)
        self.seq += len(data)

    def raw_write(self, data):
        while data:
            self.segment(0x10, data[:9000])
            data = data[9000:]

    def raw_read(self):
        d = self.q.get(timeout=30)
        if d is None:
            raise EOFError
        return d

    def start_tls(self, ctx):
        self.inc, self.outg = ssl.MemoryBIO(), ssl.MemoryBIO()
        self.inc.write(self.buf)
        self.buf = b""
        self.tls = ctx.wrap_bio(self.inc, self.outg, server_side=True)
        self.turn(self.tls.do_handshake)

    def turn(self, f):
        while True:
            try:
                with self.lock:
                    r = f()
                break
            except ssl.SSLWantReadError:
                self.flush()
                d = self.raw_read()
                with self.lock:
                    self.inc.write(d)
        self.flush()
        return r

    def flush(self):
        with self.lock:
            d = self.outg.read()
            if d:
                self.raw_write(d)

    def some(self):
        return self.turn(lambda: self.tls.read(65536)) if self.tls else self.raw_read()

    def read(self, n):
        while len(self.buf) < n:
            self.buf += self.some()
        d, self.buf = self.buf[:n], self.buf[n:]
        return d

    def write(self, data):
        if self.tls:
            with self.lock:
                self.tls.write(data)
                self.flush()
        else:
            self.raw_write(data)


class IPhone:
    """an iPhone on the cable: USB requests, configuration, multiplexor, lockdown, NCM"""

    def __init__(self, path):
        self.srv = socket.socket(socket.AF_UNIX)
        self.srv.bind(path)
        self.srv.listen(1)
        self.s, self.w, self.m = None, threading.Lock(), threading.RLock()
        self.plugged, self.devno, self.carplay = False, 4, False
        self.log, self.pairs, self.known = [], 0, set()
        self.say_pending = 2
        self.key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        self.ctx, self.record = None, None
        self.iap2 = queue.Queue()
        self.reset()
        self.tap = os.open("/dev/net/tun", os.O_RDWR)
        fcntl.ioctl(self.tap, 0x400454ca, struct.pack("16sH22x", TAP.encode(), 0x0002 | 0x1000))   # a tap, no extra header
        for c in ("ip link set lo up", "ip link set %s address 02:11:22:33:44:55" % TAP, "ip link set %s up" % TAP):
            subprocess.run(c.split(), check=True)
        threading.Thread(target=self.accept, daemon=True).start()
        threading.Thread(target=self.from_tap, daemon=True).start()

    def reset(self):
        self.config, self.alt, self.streams = 1, 0, {}
        self.muxb, self.muxseq, self.version = b"", 0, False
        self.ntb = b""
        self.ntbseq = 0

    # ---- USB ----
    def out(self, t, no, data=b""):
        with self.w:
            if self.s:
                try:
                    self.s.sendall(struct.pack("<BBHI", ord(t), no, 0, len(data)) + data)
                except OSError:
                    pass

    def plug(self, carplay=False):
        self.reset()
        self.devno += 1
        self.carplay, self.plugged = carplay, True
        self.out("P", self.devno, bytes([carplay]))

    def unplug(self):
        self.plugged = False
        for s in self.streams.values():
            s.q.put(None)
        self.out("R", 0)

    def accept(self):
        while True:
            c = self.srv.accept()[0]
            if self.plugged:                    # a new session process: a fresh connection through the multiplexor
                for s in self.streams.values():
                    s.q.put(None)
                self.muxb, self.muxseq, self.version, self.streams = b"", 0, False, {}
            self.s = c
            if self.plugged:
                self.reset()
                self.out("P", self.devno, bytes([self.carplay]))
            threading.Thread(target=self.serve, args=(c,), daemon=True).start()

    def serve(self, c):
        f = c.makefile("rb")
        block = b""
        while True:
            try:
                h = f.read(8)
            except OSError:
                return
            if len(h) < 8:
                return
            t, no, _, n = struct.unpack("<BBHI", h)
            d = f.read(n)
            t = chr(t)
            if t == "C":
                self.control(d)
            elif t == "S":
                self.config = no
                self.log.append("configuration %d" % no)
            elif t == "I":
                self.alt = no
                self.log.append("alternate %d" % no)
            elif t == "O" and no == 0x04:
                self.mux_in(d)
            elif t == "O" and no == 0x06:   # cp_usb.c sends USB packets of 512 bytes; a shorter one ends the block
                block += d
                if len(d) % 512:
                    self.ncm_in(block)
                    block = b""

    def control(self, d):
        rtype, req, value, index, n = struct.unpack("<BBHHB", d[:7])
        self.log.append("request %02x %02x %d %d %s" % (rtype, req, value, index, d[7:].hex()))
        if req == 0x52:
            self.out("c", 0, b"\1")

            def again():        # it leaves, shows up briefly under one number, then for good under another
                time.sleep(0.2)
                self.unplug()
                time.sleep(0.2)
                self.plug(True)
                time.sleep(0.4)
                self.unplug()
                time.sleep(0.1)
                self.plug(True)
            threading.Thread(target=again, daemon=True).start()
        elif req == 0x80:
            self.out("c", 0, struct.pack("<HHIHHHHIHHHH", 28, 3, 65536, 4, 0, 4, 0, 65536, 4, 0, 4, 0))
        else:
            self.out("c", 0, b"")

    # ---- the multiplexor and lockdown ----
    def mux(self, proto, payload):
        with self.m:
            f = struct.pack(">IIIHH", proto, 16 + len(payload), 0xfeedface, self.muxseq, 0) + payload
            self.muxseq = (self.muxseq + 1) & 0xffff
            for i in range(0, len(f), 700):      # in pieces, as USB may cut them
                self.out("D", 0x85, f[i:i + 700])

    def mux_in(self, d):
        self.muxb += d
        while len(self.muxb) >= 8:
            proto, n = struct.unpack(">II", self.muxb[:8])
            if len(self.muxb) < n:
                return
            f, self.muxb = self.muxb[:n], self.muxb[n:]
            if proto == 0:
                assert f == struct.pack(">IIIII", 0, 20, 2, 0, 0), f.hex()
                self.version = True
                self.out("D", 0x85, f)
                continue
            assert self.version and struct.unpack(">I", f[8:12])[0] == 0xfeedface
            if proto == 2:
                assert f[16:] == b"\7"
                continue
            assert proto == 6
            sport, dport, seq, ack, off, flags = struct.unpack(">HHIIBB", f[16:30])
            data = f[16 + (off >> 4) * 4:]
            if flags & 2:
                if dport not in (62078, 50001):
                    self.mux(6, struct.pack(">HHIIBBHHH", dport, sport, 0, seq + 1, 0x50, 0x14, 0, 0, 0))
                    continue
                s = self.streams[sport] = Stream(self, sport, dport, seq + 1)
                s.segment(0x12)
                s.seq += 1
                threading.Thread(target=self.lockdown if dport == 62078 else self.carkit, args=(s,), daemon=True).start()
                continue
            s = self.streams.get(sport)
            if not s:
                continue
            if data:
                s.ack = seq + len(data)
                s.q.put(data)
            if flags & 1:
                s.q.put(None)

    def lockdown(self, s):
        try:
            while True:
                req = plistlib.loads(s.read(struct.unpack(">I", s.read(4))[0]))
                name = req["Request"]
                a, tls = {"Request": name}, False
                if name == "GetValue" and req["Key"] == "BluetoothAddress":
                    check("the iPhone's Bluetooth address is asked for inside TLS", s.tls is not None)
                    a["Value"] = "02:ab:cd:00:05:a8"
                elif name == "GetValue":
                    a["Value"] = self.key.public_key().public_bytes(serialization.Encoding.PEM, serialization.PublicFormat.PKCS1)
                elif name == "Pair":
                    a.update(self.pair(req["PairRecord"]))
                elif name == "StartSession":
                    if req["HostID"] not in self.known:
                        a["Error"] = "InvalidHostID"
                    else:
                        a["EnableSessionSSL"] = tls = True
                        a["SessionID"] = "S1"
                elif name == "StartService":
                    check("CarPlay's service is asked for inside TLS", s.tls is not None and req["Service"] == "com.apple.carkit.service")
                    a.update(Port=50001, EnableServiceSSL=True)
                x = plistlib.dumps(a)
                s.write(struct.pack(">I", len(x)) + x)
                self.log.append(name)
                if tls:
                    s.start_tls(self.ctx)
        except (EOFError, queue.Empty):
            pass

    def pair(self, rec):
        self.pairs += 1
        if self.say_pending:
            self.say_pending -= 1
            return {"Error": "PairingDialogResponsePending"}
        root, host, dev = (x509.load_pem_x509_certificate(rec[k]) for k in ("RootCertificate", "HostCertificate", "DeviceCertificate"))
        for c in (root, host, dev):
            root.public_key().verify(c.signature, c.tbs_certificate_bytes, padding.PKCS1v15(), c.signature_hash_algorithm)
        check("the pair record: three certificates, signed by the root, the iPhone's on its own key",
              dev.public_key().public_numbers() == self.key.public_key().public_numbers() and len(rec["HostID"]) == 36)
        self.record = rec
        self.known = {rec["HostID"]}
        with tempfile.NamedTemporaryFile(suffix=".pem") as f:
            f.write(rec["DeviceCertificate"] + self.key.private_bytes(
                serialization.Encoding.PEM, serialization.PrivateFormat.TraditionalOpenSSL, serialization.NoEncryption()))
            f.flush()
            self.ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            self.ctx.load_cert_chain(f.name)
        self.ctx.load_verify_locations(cadata=rec["RootCertificate"].decode())
        self.ctx.verify_mode = ssl.CERT_REQUIRED        # the car has to show the record's root certificate
        return {"EscrowBag": os.urandom(32)}

    def carkit(self, s):
        """TLS, then iAP2 for the Phone class of the wireless test, through a socket pair"""
        try:
            s.start_tls(self.ctx)
            a, b = socket.socketpair()

            def down():
                while True:
                    d = b.recv(65536)
                    if not d:
                        return
                    try:
                        s.write(d)
                    except Exception:           # the cable is out
                        return
            threading.Thread(target=down, daemon=True).start()
            self.iap2.put(a)
            while True:
                b.sendall(s.some())
        except (EOFError, queue.Empty, OSError) as e:
            if isinstance(e, ssl.SSLError):
                print("iPhone: TLS error: %s" % e, flush=True)

    # ---- the USB network: blocks of frames <-> this PC's own IPv6 ----
    def ncm_in(self, d):
        assert self.alt == 1 and self.config == 6
        assert d[:4] == b"NCMH" and struct.unpack("<H", d[8:10])[0] in (len(d), len(d) - 1) and len(d) % 512, "block"
        at, n = struct.unpack("<HH", d[20:24])
        os.write(self.tap, d[at:at + n])

    def from_tap(self):
        os.set_blocking(self.tap, False)
        while True:
            frames = []
            try:
                while len(frames) < 8:
                    frames.append(os.read(self.tap, 2000))
            except BlockingIOError:
                pass
            if not frames:
                time.sleep(0.001)
                continue
            if not (self.plugged and self.alt == 1):
                continue
            # several frames in one block, the last bytes of a long one in the next transfer
            at, table, body = 12 + 8 + 4 * (len(frames) + 1), b"", b""
            for f in frames:
                table += struct.pack("<HH", at + len(body), len(f))
                body += f
            b = struct.pack("<4sHHHH", b"NCMH", 12, self.ntbseq & 0xffff, at + len(body), 12) + \
                struct.pack("<4sHH", b"NCM0", 8 + 4 * (len(frames) + 1), 0) + table + b"\0\0\0\0" + body
            self.ntbseq += 1
            if len(b) % 512 == 0:
                b += b"\0"
            for i in range(0, len(b), 4096):
                self.out("D", 0x87, b[i:i + 4096])


def power(v, freq, rate):
    c = sum(x * math.cos(2 * math.pi * freq * i / rate) for i, x in enumerate(v))
    s = sum(x * math.sin(2 * math.pi * freq * i / rate) for i, x in enumerate(v))
    return 2 * math.hypot(c, s) / max(1, len(v))


class Sound:
    """CarPlay's session by cable for its sound: LPCM over UDP, each stream on ports of its own"""

    def __init__(self, host, port):
        self.host = host
        self.s = socket.create_connection((host, port))
        self.r = Rtsp(self.s)
        self.info = plistlib.loads(self.r.request("GET", "/info")[1])
        self.shared = ct.pair(self.r)
        st = self.setup({"timingPort": 9, "name": "iPhone"})
        self.ev = socket.create_connection((host, st["eventPort"]))
        evc = Cipher2(hkdf(self.shared, "Events-Salt", "Events-Write-Encryption-Key"), hkdf(self.shared, "Events-Salt", "Events-Read-Encryption-Key"))

        def events():
            try:
                while evc.open(self.ev.recv(4096)) is not None:
                    pass
            except Exception:
                pass
        threading.Thread(target=events, daemon=True).start()

    def setup(self, d):
        return plistlib.loads(self.r.request("SETUP", "/1", plistlib.dumps(d, fmt=plistlib.FMT_BINARY))[1])

    def stream(self, audio_type, fmt, conn, mic=None):
        d = {"type": 100, "audioType": audio_type, "audioFormat": fmt, "streamConnectionID": conn, "framesPerPacket": 320}
        if mic:
            d["dataPort"] = mic.getsockname()[1]
        a = self.setup({"streams": [d]})["streams"]
        check(audio_type + " by cable: taken", len(a) == 1 and a[0]["dataPort"] > 0 and self.r.request("RECORD", "/1")[0] == 200)
        return a[0]["dataPort"], *(hkdf(self.shared, "DataStream-Salt%d" % conn, "DataStream-%s-Encryption-Key" % x) for x in ("Output", "Input"))

    def play(self, port, key, freq, seconds, rate, channels):
        out = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
        to = socket.getaddrinfo(self.host, port, type=socket.SOCK_DGRAM)[0][4]
        n, t0 = 320 if rate == 16000 else 240, time.time()
        for i in range(int(seconds * rate / n)):
            v = [int(8000 * math.sin(2 * math.pi * freq * k / rate)) for k in range(i * n, i * n + n) for _ in range(channels)]
            h = struct.pack(">BBHII", 0x80, 0x60, i & 0xffff, i * n, 0)
            nonce = struct.pack("<Q", i)
            out.sendto(h + ChaCha20Poly1305(key).encrypt(b"\0" * 4 + nonce, struct.pack(">%dh" % len(v), *v), h[4:12]) + nonce, to)
            time.sleep(max(0, t0 + (i + 1) * n / rate - time.time()))

    def over(self, t=8):
        self.s.settimeout(t)
        try:
            return self.s.recv(1) == b""
        except ConnectionError:
            return True
        except socket.timeout:
            return False


def children(pid):
    with open("/proc/%d/task/%d/children" % (pid, pid)) as f:
        return [int(x) for x in f.read().split()]


def main():
    d = tempfile.mkdtemp()
    usb, hold, nav, ram, lport = d + "/usb", d + "/hold", d + "/nav.state", sys.argv[3], 18569
    os.mkdir(d + "/state")
    with open(d + "/state/car.bt", "w") as f:       # as the wireless run leaves them
        f.write("02:AB:CD:00:07:64")
    with open(d + "/state/car.name", "w") as f:
        f.write("BMW 12345")
    with open(d + "/pidin", "w") as f:              # the car's process list, with BMW's handler of this iPhone in it
        f.write('#!/bin/sh\n[ -f %s ] && { echo "$(cat %s) io-fs-media -dipod,transport=usb:busno=1,devno=5,iface=1 -c"; '
                'echo "1 io-fs-media -dipod,transport=ser:dev=/dev/IAP1,mount=/fs/btipod"; }\n' % (hold, hold))
    os.chmod(d + "/pidin", 0o755)
    bmw = subprocess.Popen(["sh", "-c", "trap '' TERM; while :; do sleep 1; done"])
    with open(hold, "w") as f:
        f.write("%d" % bmw.pid)
    threading.Thread(target=bmw.wait, daemon=True).start()

    phone = IPhone(usb)
    link = subprocess.Popen([sys.argv[2], str(lport), "sound"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    out, log = [], []
    threading.Thread(target=lines, args=(link, out), daemon=True).start()
    cmd = [sys.argv[1], "--usb", "--state", d + "/state", "--link-port", str(lport), "--nav", nav]
    env = dict(os.environ, PATH=d + ":" + os.environ["PATH"], FAKE_USB=usb, FAKE_HOLD=hold,
               ASAN_OPTIONS="detect_leaks=0")       # one process per session: what it holds goes with it
    car = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=d, env=env)
    threading.Thread(target=lines, args=(car, log), daemon=True).start()
    keep = []

    def iap2(name, t=60):
        """from the iAP2 link to CarPlayStartSession; the address and port the car gives"""
        s = phone.iap2.get(timeout=t)
        keep.append(s)
        p = w.Phone(s.fileno())
        p.forget = 0
        keep.append(p)
        end = time.time() + 10
        while p.rx is None and time.time() < end:
            p.pump(0.1)
        check(name + "iAP2 link", p.rx is not None and "marker" in p.seen)
        p.send(0x1d00)
        ident = dict(params(p.wait(0x1d01)))
        sent = struct.unpack(">%dH" % (len(ident[6]) // 2), ident[6])
        tr = dict(params(ident[16]))
        check(name + "identification: the USB transport with the NCM interface, the car's Bluetooth address and name, no hotspot",
              tr[3] == b"\2" and 24 not in ident and 0x5703 not in sent and 0xae03 in sent and 30 in ident
              and dict(params(ident[17]))[3] == w.BT and ident[0] == b"BMW 12345\0")
        p.send(0x1d02)
        p.send(0xaa00)
        check(name + "certificate", dict(params(p.wait(0xaa01)))[0] == b"test certificate")
        p.send(0xaa02, prm(0, bytes(range(20))))
        check(name + "signature", dict(params(p.wait(0xaa03)))[0][:20] == bytes(range(20)))
        p.send(0xaa05)
        check(name + "100 mA offered", dict(params(p.wait(0xae03)))[0] == struct.pack(">H", 100))
        p.send(0x4300, prm(0, prm(0, b"\1")))
        st = dict(params(p.wait(0x4301)))
        host = dict(params(st[0]))[0][:-1].decode()
        check(name + "CarPlayStartSession by cable: %s" % host, host == "fe80::a0:b0ff:fec0:d0e0" and 1 not in st and len(st[4]) == 65)
        return p, host + "%" + TAP, struct.unpack(">I", st[2])[0]

    def carplay(name, host, port):
        w.carplay.after = len(out)
        return w.carplay(host, port, link, out, name, one=False)

    def gone(name, t=10):
        wait_line(out, "down", t, w.carplay.after)
        check(name, True)

    try:
        eventually("waits for an iPhone", lambda: any("waiting up to" in x for x in log))
        time.sleep(0.5)
        first = children(car.pid)
        check("one session process", len(first) == 1)
        phone.plug()
        eventually("the CarPlay request", lambda: any(x.startswith("request c0 52 0 4") for x in phone.log), 15)
        check("BMW's handler had to let go first, the Bluetooth one was left alone", bmw.poll() is not None
              and sum("ending the car's iPod handler" in x for x in log) == 1)
        eventually("the CarPlay configuration, asked for once", lambda: "configuration 6" in phone.log, 15)
        check("one request", sum(x.startswith("request c0 52") for x in phone.log) == 1)
        eventually("the iPhone asks \"Trust This Computer?\"", lambda: os.path.exists(ram + "trust"), 90)
        p, host, port = iap2("1: ", 90)
        check("16 bit blocks of 16 KB chosen, then the network switched on",
              "request 21 84 0 2 " in phone.log and "request 21 86 0 2 00400000" in phone.log
              and phone.log.index("alternate 1") > phone.log.index("request 21 86 0 2 00400000"))
        check("\"Trust\" answered: asked three times, the flag is gone", phone.pairs == 3 and not os.path.exists(ram + "trust"))
        a = carplay("1: ", host, port)
        p.send(0x5202, prm(1, b"\0\0") + prm(3, b"\2") + prm(4, b"Main Street\0"))
        p.send(0x5201, prm(1, b"\1") + prm(10, struct.pack(">I", 250)) + prm(11, b"250\0") + prm(12, b"\2") + prm(13, b"\0\0"))
        eventually("directions for the cluster", lambda: os.path.exists(nav) and "road=Main Street" in open(nav).read())

        phone.unplug()
        gone("unplugged: the session's end reaches nbt-aad")
        eventually("the next session process waits", lambda: children(car.pid) not in ([], first), 10)
        check("the directions are gone", not os.path.exists(nav))
        os.remove(hold)
        phone.log.clear()
        phone.plug(True)
        p, host, port = iap2("2: ")
        check("plugged in again: no \"Trust\" any more, no CarPlay request", phone.pairs == 3 and not any(x.startswith("request c0 52") for x in phone.log))
        b = carplay("2: ", host, port)
        for x in b:                                 # the iPhone ends CarPlay, the cable stays
            x.close()
        gone("2: ended by the iPhone")
        second = children(car.pid)
        eventually("no session for 15 s: a new try", lambda: children(car.pid) not in ([], second), 40)
        phone.known = set()                         # "Reset Location & Privacy": the iPhone does not know the car any more
        while not phone.iap2.empty():
            phone.iap2.get()
        phone.unplug()
        time.sleep(0.5)
        phone.plug(True)
        p, host, port = iap2("3: ", 60)
        check("forgotten by the iPhone: paired again", phone.pairs == 4)
        c = carplay("3: ", host, port)

        third = children(car.pid)
        os.kill(third[0], signal.SIGKILL)
        gone("the session process is killed: nbt-aad is told")
        eventually("and replaced", lambda: children(car.pid) not in ([], third), 10)
        p, host, port = iap2("4: ", 60)
        carplay("4: ", host, port)

        t0 = time.time()
        car.terminate()
        check("ends when told (%.1f s)" % (time.time() - t0), car.wait(12) == 0)
        eventually("the USB stack was left tidy", lambda: "fake usb: disconnected" in log[-4:], 3)
        bad = [x for x in log if x.startswith("FAKE USB:")]
        check("no transfer with a time limit, none left at a disconnect %s" % bad[:3], not bad)
        check("no sanitizer report", not any("runtime error" in x or "Sanitizer" in x for x in log))

        car = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=d, env=env)
        eventually("started again", lambda: len(children(car.pid)) == 1)
        time.sleep(1)
        child = children(car.pid)[0]
        car.kill()
        car.wait()

        def ended():
            try:
                with open("/proc/%d/stat" % child) as f:
                    return f.read().split(") ")[1][0] == "Z"
            except FileNotFoundError:
                return True
        eventually("the service is killed: its session process does not stay behind", ended, 10)
        check("without --sound: nothing about sound was asked", not any(x.startswith("sound 1") for x in out))

        # ---- a pairing file lost or cut off by a power cut ----
        key = d + "/state/pair-root-key.pem"

        def service():
            nonlocal car
            phone.unplug()
            while not phone.iap2.empty():
                phone.iap2.get()
            log.clear()
            car = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=d, env=env)
            threading.Thread(target=lines, args=(car, log), daemon=True).start()

        def paired_again(name, n):
            phone.plug(True)
            iap2(name, 60)
            check(name + "\"Trust\" is asked for again, and CarPlay comes", phone.pairs > n and os.path.getsize(key) > 1000)
            car.terminate()
            check(name + "ends when told", car.wait(12) == 0)
        n = phone.pairs
        open(key, "w").close()
        service()
        eventually("the root key is empty: a new one before the iPhone is there", lambda: any("made ahead: stored" in x for x in log), 60)
        paired_again("lost key: ", n)
        with open(key) as f:
            old = f.read()
        with open(key, "w") as f:
            f.write(old[:900])
        phone.say_pending = 1000                    # nobody answers "Trust" this time
        service()
        phone.plug(True)
        eventually("the root key is cut off: a new one, \"Trust\" is asked for", lambda: os.path.exists(ram + "trust") and os.path.getsize(key) > 1000, 60)
        car.terminate()
        car.wait(12)
        phone.say_pending, n = 0, phone.pairs
        service()
        paired_again("unanswered: ", n)

        # ---- sound and calls over the cable ----
        phone.unplug()
        while not phone.iap2.empty():
            phone.iap2.get()
        env.update(LD_LIBRARY_PATH=sys.argv[4], A2I_DIR=d)
        with open(d + "/mic", "w") as f:
            f.write("6000")
        log.clear()
        car = subprocess.Popen(cmd + ["--sound"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=d, env=env)
        threading.Thread(target=lines, args=(car, log), daemon=True).start()
        time.sleep(1)
        phone.plug(True)

        def tell(what):
            link.stdin.write(what + "\n")
            link.stdin.flush()

        def played(since):
            with open(d + "/input_stereo_3.pcm", "rb") as f:
                f.seek(since)
                b = f.read()
            return struct.unpack("<%dh" % (len(b) // 2), b)[::2]
        p, host, port = iap2("sound: ", 90)
        n = len(out)
        s = Sound(host, port)
        f = {(x["type"], x["audioType"]): x for x in s.info["audioFormats"]}
        check("/info by cable: LPCM music, calls and the microphone, no stream 102", f[(100, "media")]["audioOutputFormats"] == 0x8800 and
              f[(100, "telephony")]["audioInputFormats"] == 0x14 and all(k[0] != 102 for k in f))
        wait_line(out, "up 1", 5, n)
        check("the helper is told, and which iPhone it is", os.path.exists(ram + "sound") and open(ram + "phone").read().strip() == "02:AB:CD:00:05:A8")
        at = os.path.getsize(d + "/input_stereo_3.pcm")
        port_, key, _ = s.stream("media", 0x8000, 41)
        th = threading.Thread(target=s.play, args=(port_, key, 440, 3, 48000, 2))
        th.start()
        n = wait_line(out, "sound 1", 3, n)
        tell("answer 2")
        th.join()
        n = wait_line(out, "sound 0", 6, n)
        v = [x for x in played(at)]
        i = next(k for k in range(len(v)) if abs(v[k]) > 1000)
        level = power(v[i + 24000:i + 72000], 440, 48000)
        check("music by cable is heard: 440 Hz, level %d" % level, 7000 < level < 9000)
        s.r.request("TEARDOWN", "/1", plistlib.dumps({"streams": [{"type": 100}]}, fmt=plistlib.FMT_BINARY))
        ear = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
        ear.bind(("::", 0))
        ear.settimeout(0.3)
        at = os.path.getsize(d + "/input_stereo_3.pcm")
        port_, key, mkey = s.stream("telephony", 0x10, 42, ear)
        n = wait_line(out, "sound 1", 3, n)
        tell("answer 2")
        heard, end = b"", time.time() + 2
        while time.time() < end:
            try:
                x = ear.recv(4096)
            except socket.timeout:
                continue
            heard += ChaCha20Poly1305(mkey).decrypt(b"\0" * 4 + x[-8:], x[12:-8], x[4:12])
        m = struct.unpack(">%dh" % (len(heard) // 2), heard)
        check("a call by cable hears the driver: %.1f s, level %d" % (len(m) / 16000, power(m[8000:], 440, 16000)), 20000 < len(m) < 40000 and power(m[8000:], 440, 16000) > 4000)
        s.play(port_, key, 1000, 2, 16000, 1)
        level = power(played(at)[-48000 - 9600:-9600], 1000, 48000)
        check("and is heard: 1000 Hz, level %d" % level, level > 5000)
        s.r.request("TEARDOWN", "/1", plistlib.dumps({"streams": [{"type": 100}]}, fmt=plistlib.FMT_BINARY))
        n = wait_line(out, "sound 0", 6, n)
        s.stream("telephony", 0x10, 43)              # a car that refuses: this session ends, the next goes without sound
        for _ in range(3):
            n = wait_line(out, "sound 1", 5, n) + 1
            tell("answer 3")
        check("refused three times: the session ends, no flag any more", s.over() and not os.path.exists(ram + "sound") and os.path.exists(ram + "no-sound"))
        old = children(car.pid)
        phone.unplug()
        eventually("the next session process", lambda: children(car.pid) not in ([], old), 20)
        while not phone.iap2.empty():
            phone.iap2.get()
        phone.plug(True)
        p, host, port = iap2("no sound: ", 60)
        n = len(out)
        s = Sound(host, port)
        check("the next session leaves sound and calls to Bluetooth", "audioFormats" not in s.info)
        wait_line(out, "up 1", 5, n)
        check("and no flag", not os.path.exists(ram + "sound"))
        car.terminate()
        check("with sound it ends when told too", car.wait(12) == 0 and not os.path.exists(ram + "phone"))
        check("no sanitizer report, with sound", not any("runtime error" in x or "Sanitizer" in x for x in log))
        check("the iPhone's address is not in the log", not any("5a:a8" in x.lower() for x in log))
        keep.append(s)
        keep.extend([a, b, c])
    except BaseException:       # check() leaves with SystemExit
        print("--- iPhone: %s\n--- nbt-aad:\n" % phone.log[-25:] + "\n".join(x[:150] for x in out[-10:]) +
              "\n--- nbt-carplay:\n" + "\n".join(log[-70:]))
        raise
    finally:
        subprocess.run(["pkill", "-KILL", "-P", str(car.pid)])
        car.kill()
        link.kill()
        bmw.kill()
    print("ALL OK")


if __name__ == "__main__":
    code = 1
    try:
        main()
        code = 0
    except SystemExit:
        pass
    except BaseException:
        traceback.print_exc()
    sys.stdout.flush()
    sys.stderr.flush()
    os._exit(code)      # its threads still hang at sockets

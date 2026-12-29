"""Host test of wireless CarPlay on iDrive 4, all of it but the car: plays the iPhone against the real nbt-carplay and
the real nbt-aad end of the link (carplay_link_host).

SPDX-License-Identifier: GPL-3.0-only

Bluetooth: a pseudo terminal in place of /dev/nbtcp0. The iPhone answers the marker, acknowledges (it allows one packet
at a time, forgets one acknowledgement and refuses two things of the first identification), checks the chip's answer, asks
for the hotspot, and gets the address. Then it comes over "Wi-Fi" (loopback) to ONE port for control, event and screen.

  python3 tests/test_carplay_wireless.py NBT_CARPLAY LINK_HOST [BT_HELPER RAM_FOLDER]
LINK_HOST: carplay_link_host, or carplay_main_host (main.cpp's CarPlay part, the real VideoManager and decoder code).
BT_HELPER: `--id4-bt carplay` against the stand-in car (fake_sac): it writes the settings and makes the link.
"""
import os
import plistlib
import pty
import select
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import tty

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import carplay_test as ct
from carplay_test import check, hkdf, Cipher2, Rtsp, nonce_counter
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305

SSID, KEY = "Direct-BMW 12345", "abcdefgh12345678"
BT = bytes.fromhex("02abcd000764")


def csum(b):
    return (0x100 - sum(b)) & 0xff


def params(b):
    out, at = [], 0
    while at + 4 <= len(b):
        n, i = struct.unpack(">HH", b[at:at + 4])
        assert n >= 4 and at + n <= len(b), "parameter lengths"
        out.append((i, b[at + 4:at + n]))
        at += n
    assert at == len(b)
    return out


def prm(i, data=b""):
    return struct.pack(">HH", len(data) + 4, i) + data


class Phone:
    """the iPhone's end of the iAP2 link"""

    def __init__(self, fd):
        self.fd, self.buf, self.rx, self.seq, self.messages, self.csm = fd, b"", None, 41, [], b""
        self.forget = 1        # acknowledgements left out: the car has to send that packet again
        self.unacked = 0
        self.seen = []

    def packet(self, control, payload=b"", session=0, seq=None):
        h = struct.pack(">HHBBBB", 0xff5a, 9 + (len(payload) + 1 if payload else 0), control,
                        self.seq if seq is None else seq, self.rx or 0, session)
        os.write(self.fd, h + bytes([csum(h)]) + (payload + bytes([csum(payload)]) if payload else b""))

    def send(self, mid, body=b""):
        self.seq = (self.seq + 1) & 0xff
        self.packet(0x40, struct.pack(">HHH", 0x4040, len(body) + 6, mid) + body, 10)

    def pump(self, t):
        if not select.select([self.fd], [], [], t)[0]:
            return
        self.buf += os.read(self.fd, 65536)
        while len(self.buf) >= 9:
            if self.buf[:2] == b"\xff\x55":
                self.buf = self.buf[6:]
                self.seen.append("marker")
                continue
            assert self.buf[:2] == b"\xff\x5a", self.buf[:16].hex()
            n = struct.unpack(">H", self.buf[2:4])[0]
            if len(self.buf) < n:
                return
            p, self.buf = self.buf[:n], self.buf[n:]
            assert csum(p[:8]) == p[8], "header checksum"
            control, seq, session = p[4], p[5], p[7]
            body = p[9:-1]
            if body:
                assert csum(body) == p[-1], "payload checksum"
            if control & 0x80:
                self.syn, self.rx = body, seq
                # version 1, one packet at a time, 1000 bytes
                self.packet(0xc0, bytes([1, 1, 0x03, 0xe8, 0x0f, 0xa0, 0x01, 0xf4, 4, 1, 10, 0, 2, 12, 1, 2]))
                continue
            if not body:
                continue
            if self.forget and self.csm == b"" and seq == 101:   # the second packet's acknowledgement gets lost
                self.forget = 0
                self.seen.append("forgotten")
                continue
            if seq == (self.rx + 1) & 0xff:
                self.rx = seq
                if session == 10:
                    self.csm += body
            self.packet(0x40)
            while len(self.csm) >= 6:
                n, mid = struct.unpack(">HH", self.csm[2:6])
                if len(self.csm) < n:
                    break
                self.messages.append((mid, self.csm[6:n]))
                self.csm = self.csm[n:]

    def wait(self, mid, t=10):
        end = time.time() + t
        while time.time() < end:
            for i, (m, b) in enumerate(self.messages):
                if m == mid:
                    del self.messages[i]
                    return b
            self.pump(0.1)
        check("message %04x from the car (has %s)" % (mid, ["%04x" % m for m, _ in self.messages]), False)


def lines(proc, out):
    for ln in proc.stdout:
        out.append(ln.rstrip("\n"))


def wait_line(out, what, t=5, after=0):
    end = time.time() + t
    while time.time() < end:
        for i in range(after, len(out)):
            if out[i].startswith(what):
                return i
        time.sleep(0.02)
    check("line %r (last ones: %s)" % (what, out[-5:]), False)


def carplay(host, port, link, out, name, one=True, night=None):
    """the iPhone over Wi-Fi: everything on one port; one=False: by cable (test_carplay_cable.py), each has its own"""
    s = socket.create_connection((host, port))
    r = Rtsp(s)
    status, body = r.request("GET", "/info")
    info = plistlib.loads(body)
    check(name + "/info", status == 200 and info["name"] == "BMW 12345" and info["bluetoothIDs"] == ["02:AB:CD:00:07:64"]
          and info["displays"][0]["heightPixels"] == 480)
    shared = ct.pair(r)
    status, body = r.request("SETUP", "/1", plistlib.dumps({"timingPort": 9, "name": "iPhone"}, fmt=plistlib.FMT_BINARY))
    st = plistlib.loads(body)
    check(name + "event port", (st["eventPort"] == port) == one)
    ev = socket.create_connection((host, st["eventPort"]))
    evc = Cipher2(hkdf(shared, "Events-Salt", "Events-Write-Encryption-Key"),
                  hkdf(shared, "Events-Salt", "Events-Read-Encryption-Key"))
    up = wait_line(out, "up 1", 5, carplay.after)
    conn = 77
    status, body = r.request("SETUP", "/1", plistlib.dumps({"streams": [{"type": 110, "streamConnectionID": conn}]},
                                                             fmt=plistlib.FMT_BINARY))
    st = plistlib.loads(body)["streams"][0]
    check(name + "screen port", (st["dataPort"] == port) == one)
    sc = socket.create_connection((host, st["dataPort"]))
    time.sleep(0.6)   # silent at first: still the screen's, not a control connection
    check(name + "a second control connection next to them",
          Rtsp(socket.create_connection((host, port))).request("GET", "/info")[0] == 200)
    skey = hkdf(shared, "DataStream-Salt%d" % conn, "DataStream-Output-Encryption-Key")
    sps, pps = bytes.fromhex("6764001facd9405005bb01"), bytes.fromhex("68ebecb22c")
    avcc = bytes([1, 0x64, 0, 0x1f, 0xff, 0xe1]) + struct.pack(">H", len(sps)) + sps + b"\1" + struct.pack(">H", len(pps)) + pps
    head = bytearray(128)
    struct.pack_into("<I", head, 0, len(avcc))
    head[4] = 1
    sc.sendall(bytes(head) + avcc)
    nals = [b"\x65" + os.urandom(70000), b"\x41" + os.urandom(200)]
    for i, nal in enumerate(nals):
        payload = struct.pack(">I", len(nal)) + nal
        head = bytearray(128)
        struct.pack_into("<I", head, 0, len(payload) + 16)
        sc.sendall(bytes(head) + ChaCha20Poly1305(skey).encrypt(nonce_counter(i), payload, bytes(head)))
    a = wait_line(out, "config ", 5, up)
    check(name + "parameters at nbt-aad", out[a] == "config 00000001" + sps.hex() + "00000001" + pps.hex())
    b = wait_line(out, "picture ", 5, a)
    c = wait_line(out, "picture ", 5, b + 1)
    check(name + "both pictures at nbt-aad", [out[b][8:], out[c][8:]] == ["00000001" + n.hex() for n in nals])

    plain, got = b"", []

    def events(n):
        nonlocal plain
        ev.settimeout(3)
        while len(got) < n:
            plain += evc.open(ev.recv(4096))
            while b"\r\n\r\n" in plain:
                h, _, rest = plain.partition(b"\r\n\r\n")
                ln = int([x for x in h.decode().split("\r\n") if x.lower().startswith("content-length")][0].split(":")[1])
                if len(rest) < ln:
                    break
                if ln:
                    got.append(plistlib.loads(rest[:ln]))
                plain = rest[ln:]
    events(1)
    check(name + "a key frame was asked for at the start", got[0]["type"] == "forceKeyFrame")
    link.stdin.write("turn -2\nkey 23 1\nkey 23 0\nfocus\n")
    link.stdin.flush()
    events(6)
    check(name + "knob, push and key frame from nbt-aad",
          [g.get("hidReport") for g in got[1:5]] == [b"\0\0\0\xfe", b"\0\0\0\0", b"\1\0\0\0", b"\0\0\0\0"] and
          got[5]["type"] == "forceKeyFrame")
    body = plistlib.dumps({"type": "requestUI", "params": {}}, fmt=plistlib.FMT_BINARY)
    ev.sendall(evc.seal(b"POST /command RTSP/1.0\r\nCSeq: 9\r\nContent-Length: %d\r\n\r\n" % len(body) + body))
    wait_line(out, "leave", 5, up)
    check(name + "the BMW icon reaches nbt-aad", True)
    if night:   # the menu app's word for both phones: 2 night, 1 day, 0 the iPhone's own
        def say(n):
            with open(night, "w") as f:
                f.write("daynight %d\n" % n)
        say(0)
        time.sleep(1.3)
        say(2)
        events(7)
        say(1)
        events(8)
        say(0)
        time.sleep(1.3)
        say(1)      # told already
        time.sleep(1.3)
        ev.setblocking(False)
        try:
            more = ev.recv(10)
        except BlockingIOError:
            more = b""
        check(name + "night, then day, each once", [(g["type"], g["params"]) for g in got[6:]] ==
              [("setNightMode", {"nightMode": True}), ("setNightMode", {"nightMode": False})] and not more)
        os.unlink(night)
    return s, ev, sc


carplay.after = 0


def main():
    helper = sys.argv[3] if len(sys.argv) > 3 else None
    d = sys.argv[4] if helper else tempfile.mkdtemp()
    cfg, node, nav = d + "/nbt-aad-id4-cp.cfg", d + "/nbtcp0", d + "/nav.state"
    bth, btlog = None, []
    port, lport = 18082, 18569
    ram = os.path.dirname(sys.argv[1]) + "/ram-"    # test_carplay_host.sh: CP_RAM
    link = subprocess.Popen([sys.argv[2], str(lport)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)
    out, log = [], []
    threading.Thread(target=lines, args=(link, out), daemon=True).start()
    car = subprocess.Popen([sys.argv[1], "--cfg", cfg, "--state", d + "/state", "--dev", node, "--if", "lo", "--port",
                            str(port), "--link-port", str(lport), "--nav", nav],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=d)
    threading.Thread(target=lines, args=(car, log), daemon=True).start()
    try:
        time.sleep(0.7)
        check("waits for the hotspot", car.poll() is None and any("waiting for the hotspot" in x for x in log))
        master, slave = pty.openpty()
        tty.setraw(slave)
        if helper:
            with open(d + "/nbt-aad-id4-ap.cfg", "w") as f:   # as `--id4-bt run` leaves it when the hotspot is on
                f.write("[WiFi]\nSSID=%s\nPassphrase=%s\nSecurityType=WPA2\n" % (SSID, KEY))
            bth = subprocess.Popen([helper, "--id4-bt", "carplay"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  env=dict(os.environ, FAKE_IPHONE="a", FAKE_NODE=node, FAKE_PTY=os.ttyname(slave)))
            threading.Thread(target=lines, args=(bth, btlog), daemon=True).start()
        else:
            with open(cfg, "w") as f:
                f.write("ssid=%s\nkey=%s\nchannel=6\nbt=02:AB:CD:00:07:64\nname=BMW 12345\n" % (SSID, KEY))
            os.symlink(os.ttyname(slave), node)
        p = Phone(master)
        end = time.time() + 15
        while "marker" not in p.seen and time.time() < end:
            p.pump(0.2)
        check("marker from the car", "marker" in p.seen)
        time.sleep(1.2)
        p.pump(0.1)
        check("no SYN before the iPhone's marker", p.rx is None)
        os.write(master, b"\xff\x55\x02")           # in two pieces
        time.sleep(0.15)
        os.write(master, b"\x00\xee\x10")
        while p.rx is None and time.time() < end + 10:
            p.pump(0.1)
        check("SYN with timeouts and three sessions", p.syn == bytes([1, 4, 255, 255, 15, 160, 1, 244, 4, 3, 10, 0, 2, 11, 2, 1, 12, 1, 2]))
        p.send(0x1d00)
        ident = dict(params(p.wait(0x1d01)))
        sent = struct.unpack(">%dH" % (len(ident[6]) // 2), ident[6])
        bt, wifi = dict(params(ident[17])), dict(params(ident[24]))
        check("identification: Bluetooth and wireless CarPlay, no USB, no power",
              16 not in ident and 18 not in ident and ident[8] == b"\0" and bt[3] == BT and wifi[1] == SSID.encode() + b"\0"
              and 0x5703 in sent and 0x4301 in sent and 0xae03 not in sent and ident[0] == b"BMW 12345\0")
        p.send(0x1d03, prm(7, struct.pack(">H", 0x5204)) + prm(30))
        again = dict(params(p.wait(0x1d01, 15)))
        check("refused: again without it", 30 not in again and 0x5204 not in struct.unpack(">%dH" % (len(again[7]) // 2), again[7])
              and len(again[7]) == len(ident[7]) - 2)
        check("the packet without an acknowledgement came again", "forgotten" in p.seen)
        p.send(0x1d02)
        p.send(0xaa00)
        check("certificate", dict(params(p.wait(0xaa01)))[0] == b"test certificate")
        p.send(0xaa02, prm(0, bytes(range(20))))
        check("signature", dict(params(p.wait(0xaa03)))[0] == bytes(range(20)) + b"\xa5" * 108)
        p.send(0xaa05)
        for m in (0x5000, 0x5200, 0xae00, 0x4157, 0x4154):
            p.wait(m)
        p.send(0x5702)
        w = dict(params(p.wait(0x5703)))
        check("hotspot for the iPhone", w[1] == SSID.encode() + b"\0" and w[2] == KEY.encode() + b"\0" and w[3] == b"\2" and w[4] == b"\6")
        p.send(0x4300, prm(1, prm(0, b"\1")))
        st = dict(params(p.wait(0x4301)))
        g = dict(params(st[1]))
        check("CarPlayStartSession, wireless", 0 not in st and g[0] == SSID.encode() + b"\0" and g[1] == KEY.encode() + b"\0" and
              g[2] == b"\6" and g[4] == b"\2" and struct.unpack(">I", st[2])[0] == port and len(st[4]) == 65)
        host = g[3][:-1].decode()
        check("address %s" % host, host == "127.0.0.1")
        t0 = time.time()
        p.wait(0x5203, 18)
        p.wait(0x5200)
        check("no directions came: asked for again after %.0f s" % (time.time() - t0), time.time() - t0 > 8)
        p.send(0x5202, prm(1, b"\0\0") + prm(3, b"\2") + prm(4, b"Main Street\0"))
        p.send(0x5201, prm(1, b"\1") + prm(10, struct.pack(">I", 250)) + prm(11, b"250\0") + prm(12, b"\2") + prm(13, b"\0\0"))
        end = time.time() + 3
        while time.time() < end and not (os.path.exists(nav) and "Main" in open(nav).read()):
            p.pump(0.1)
        t = open(nav).read()
        check("directions for the cluster", "status=1\ntype=8\n" in t and "dist_m=250" in t and "road=Main Street" in t)
        def turn_said(*want):
            end = time.time() + 3
            while time.time() < end and not any(all(w in x for w in want) for x in log):
                p.pump(0.1)
            check("the log: " + want[0], sum(all(w in x for w in want) for x in log) == 1)
        turn_said("turn 0: the iPhone's type 2, no angle, drives on the right -> arrow 8")

        # a long route (indices past 63): named before it is sent, exits by number, the driving side, off-ramps
        def nav_has(what, *want):
            end = time.time() + 3
            while time.time() < end and not all(x in open(nav).read() for x in want):
                p.pump(0.1)
            t = open(nav).read()
            check("route: " + what, all(x in t for x in want) and "\n\n" not in t)
        h = lambda *v: struct.pack(">%dh" % len(v), *v)
        go = lambda *v: p.send(0x5201, prm(1, b"\1") + prm(10, struct.pack(">I", 250)) + prm(13, h(*v)))
        go(300, 301)
        nav_has("a turn that is not there yet has no arrow", "\ntype=-1\n", "\ntype2=-1\n")
        p.send(0x5202, prm(1, h(300)) + prm(3, bytes([30])) + prm(4, b"Ring\0"))
        nav_has("the third exit, by its number", "\ntype=34\n", "\nhas_angle=0\n", "\nexit=3\n", "road=Ring\n")
        p.send(0x5202, prm(1, h(301)) + prm(3, bytes([8])) + prm(11, h(-60)))
        nav_has("an off-ramp to the left", "\ntype2=21\n")
        p.send(0x5202, prm(1, h(300)) + prm(3, bytes([30])) + prm(8, b"\1") + prm(11, h(90)))
        nav_has("left-hand traffic, with an angle", "\ntype=32\n", "\nhas_angle=1\n", "\nangle=270\n", "road=\n")
        turn_said("turn 300: the iPhone's type 30, no angle, drives on the right -> arrow 34", ", then type 8 (arrow 21)")
        turn_said("turn 300: the iPhone's type 30, angle 90, drives on the left -> arrow 32, then type 8 (arrow 21)")
        check("no street name in it", not any("turn " in x and ("Ring" in x or "Main" in x) for x in log))
        p.send(0x5204, prm(1, h(300)) + prm(2, prm(1, b"\1") + prm(3, h(0))))
        p.send(0x5201, prm(16, h(300)) + prm(18, b"\1"))
        nav_has("a lane picture past 15", "\nlanes=1h\n")
        p.send(0x5201, prm(1, b"\0"))
        nav_has("over", "\nstatus=0\n")
        go(300)
        nav_has("the next route starts empty", "\nstatus=1\n", "\ntype=-1\n")

        for status, words in ((2, "ringing (incoming)"), (4, "active (incoming)"), (0, "disconnected (incoming)")):
            p.send(0x4155, prm(0, b"+1555\0") + prm(2, bytes([status])) + prm(3, b"\1"))
            end = time.time() + 3
            while time.time() < end and not any("iap2: call " + words in x for x in log):
                p.pump(0.1)
            check("a call: " + words, any("iap2: call " + words in x for x in log))
        check("the caller is not in the log", not any("1555" in x for x in log))

        first = carplay(host, port, link, out, "1: ", night=ram + "night")
        steps = [x.split("step: ")[1] for x in log if "step: " in x]
        check("the status line's steps, in order, then none", steps == ["CarPlay: " + x for x in (
            "connecting to the iPhone", "the iPhone checks the car", "the iPhone joins the Wi-Fi", "securing the connection",
            "waiting for the picture")] and open(ram + "step").read().split(" ")[1] == "\n")
        os.unlink(node)                             # the iPhone drops Bluetooth: CarPlay goes on
        os.close(master)
        os.close(slave)
        time.sleep(1.5)
        check("Bluetooth ends, CarPlay goes on", any("CarPlay goes on" in x for x in log) and "down" not in out)
        carplay.after = len(out)
        for x in first:
            x.close()
        wait_line(out, "down", 5)
        time.sleep(0.5)
        check("the steps are gone with the session", not os.path.exists(ram + "step"))
        check("the session's end reaches nbt-aad", True)
        carplay.after = len(out)
        link.stdin.write("busy 1\n")
        link.stdin.flush()
        late = threading.Timer(3, lambda: (link.stdin.write("busy 0\n"), link.stdin.flush()))
        late.start()                                # Android Auto runs at first
        second = carplay(host, port, link, out, "2: ")
        check("refused while Android Auto ran, then taken", any(x == "up 0" or "an iPhone waits: wireless Android Auto" in x for x in out[carplay.after:]))
        n = len(out)
        link.stdin.write("giveway\n")               # the iPhone's Bluetooth is off and an Android phone has connected
        link.stdin.flush()
        wait_line(out, "taken over" if helper else "down", 3, n)
        second[0].settimeout(5)
        ended = False
        while not ended:
            try:
                ended = second[0].recv(4096) == b""
            except ConnectionError:
                ended = True
        check("an Android phone takes over: CarPlay's session is ended", any("an Android phone takes over" in x for x in log))
        check("the password is not in the log", not any(KEY in x for x in log + btlog))
        if bth:
            check("the helper called the iPhone and saw the link end", any("took our call" in x for x in btlog) and
                  any("link has ended" in x for x in btlog))
            bth.terminate()
            check("the helper ends and takes the settings away", bth.wait(10) == 0 and not os.path.exists(cfg))
        car.terminate()
        check("ends when told", car.wait(5) == 0)
    except BaseException:
        print("--- helper:\n" + "\n".join(btlog[-20:]) + "\n--- nbt-aad:\n" + "\n".join(x[:150] for x in out[-20:]) +
              "\n--- nbt-carplay:\n" + "\n".join(log[-40:]))
        raise
    finally:
        car.kill()
        link.kill()
        if bth:
            bth.kill()
    print("ALL OK")


if __name__ == "__main__":
    main()

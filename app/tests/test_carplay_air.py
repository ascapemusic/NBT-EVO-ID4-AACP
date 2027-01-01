"""Host test of iAP2 inside the CarPlay session (cp_iap2_air.c): plays the iPhone against the real nbt-carplay --sound.

SPDX-License-Identifier: GPL-3.0-only

  python3 tests/test_carplay_air.py NBT_CARPLAY LINK_HOST FAKE_A2I_FOLDER RAM_PREFIX [PART]
Parts, each with a car of its own: air (the link moves from Bluetooth into the session: song, call, a second session), order (its
connection comes before the picture's, both silent at first), silent (nobody answers on it: back to Bluetooth), off (the setting,
no own sound, an iPhone that does not offer it, a stream of another kind), back (the Wi-Fi is lost and the iPhone calls over Bluetooth),
pause (it acknowledges nothing on the link for 25 s), teardown (the session's end with a TEARDOWN; a connection closed at once). Without PART: all of them, one after the other.
"""
import os
import plistlib
import pty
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
from test_carplay_wireless import Phone, lines, params, prm, wait_line
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305

CARPLAY, LINK, A2I, RAM = sys.argv[1:5]
HOST, PORT, LPORT = "127.0.0.2", 18082, 18569
IAP = "E9459FD0-0000-4000-8000-000000000001"
SEED = -3431997079003895594


def bin_(d):
    return plistlib.dumps(d, fmt=plistlib.FMT_BINARY)


FROZEN = threading.Event()      # the iPhone's Wi-Fi is gone: no clock answers and nothing else, but nothing is closed
CLOCK = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
CLOCK.bind(("0.0.0.0", 0))
TIMING = CLOCK.getsockname()[1]


def clock():
    while True:
        d, who = CLOCK.recvfrom(100)
        if len(d) >= 32 and d[1] == 210 and not FROZEN.is_set():
            CLOCK.sendto(bytes([0x80, 211]) + bytes(6) + d[24:32] + bytes(16), who)


threading.Thread(target=clock, daemon=True).start()


class Car:
    def __init__(self, sound=True, env=()):
        Car.now = self
        self.d = tempfile.mkdtemp()
        self.node = self.d + "/nbtcp0"
        with open(self.d + "/cfg", "w") as f:
            f.write("ssid=Car\nkey=abcdefgh12345678\nchannel=6\nbt=02:AB:CD:00:07:64\nname=BMW 12345\n")
        self.out, self.log = [], []
        self.link = subprocess.Popen([LINK, str(LPORT), "sound"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        extra = ["--sound", "--sound-address", HOST, "--sound-port", "18053"] if sound else []
        self.p = subprocess.Popen([CARPLAY, "--cfg", self.d + "/cfg", "--state", self.d + "/state", "--dev", self.node, "--if", "lo", "--port",
                                   str(PORT), "--link-port", str(LPORT), "--nav", self.d + "/nav.state"] + extra, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, cwd=self.d,
                                  env=dict(os.environ, LD_LIBRARY_PATH=A2I, A2I_DIR=self.d, **dict(env)))
        for p, o in ((self.link, self.out), (self.p, self.log)):
            threading.Thread(target=lines, args=(p, o), daemon=True).start()
        self.host = HOST if sound else "127.0.0.1"
        self.logged("ready, waiting for an iPhone")

    def logged(self, what, t=8, after=0):
        end = time.time() + t
        while time.time() < end:
            for i in range(after, len(self.log)):
                if what in self.log[i]:
                    return i
            time.sleep(0.02)
        check("the car says %r" % what, False)

    def has(self, what):
        return any(what in x for x in self.log)

    def bluetooth(self):
        """a new link over Bluetooth: the iPhone's end of it"""
        self.master, self.slave = pty.openpty()
        tty.setraw(self.slave)
        os.symlink(os.ttyname(self.slave), self.node)
        return Phone(self.master)

    def bluetooth_off(self):
        os.unlink(self.node)
        os.close(self.master)
        os.close(self.slave)

    def end(self):
        self.p.terminate()
        check("ends when told", self.p.wait(8) == 0)
        self.link.kill()
        self.link.wait()        # its port is free then, for the next one


def come_up(p, air=False):
    """the iPhone's part of the start: marker, link, identification, authentication, what the car wants to know"""
    p.forget = 0
    end = time.time() + 10
    while "marker" not in p.seen and time.time() < end:
        p.pump(0.1)
    check("the car's marker", "marker" in p.seen)
    os.write(p.fd, b"\xff\x55\x02\x00\xee\x10")
    while p.rx is None and time.time() < end:
        p.pump(0.1)
    p.send(0x1d00)
    p.wait(0x1d01)
    p.send(0x1d02)
    p.send(0xaa00)
    p.wait(0xaa01)
    p.send(0xaa02, prm(0, bytes(range(20))))
    p.wait(0xaa03)
    p.send(0xaa05)
    for m in (0x5000, 0x5200, 0xae00, 0x4157, 0x4154):
        p.wait(m)
    p.send(0x4300, prm(1, prm(0, b"\1")))
    if not air:
        p.wait(0x4301)


class Air:
    """the iPhone's end of the link inside the session. Phone writes to and reads from a socket here (fd)"""

    def __init__(self, session, lists):
        self.session, self.lists, self.number = session, lists, 7
        self.a, b = socket.socketpair()
        self.phone_end = b
        self.answers, self.buf = [], b""
        self.lock = threading.Lock()
        seed = SEED & 0xffffffffffffffff
        self.c = Cipher2(hkdf(session.shared, "DataStream-Salt%d" % seed, "DataStream-Input-Encryption-Key"),
                         hkdf(session.shared, "DataStream-Salt%d" % seed, "DataStream-Output-Encryption-Key"))
        self.s = None
        session.to_phone = self.a.sendall

    def connect(self, port):
        self.s = socket.create_connection((self.session.host, port))

    def go(self):
        threading.Thread(target=self.out, daemon=True).start()
        threading.Thread(target=self.read, daemon=True).start()

    def message(self, data, kind=b"sync", command=b"comm"):
        self.number += 1
        body = bin_({"params": {"data": data}}) if self.lists else data
        return struct.pack(">I", 32 + len(body)) + kind.ljust(12, b"\0") + command + struct.pack(">Q", self.number) + b"\0" * 4 + body

    def out(self):
        try:
            while True:
                d = self.a.recv(60000)
                if not d:
                    return
                w = self.c.seal(self.message(d))
                self.s.sendall(w[:11])     # in two pieces
                time.sleep(0.002)
                self.s.sendall(w[11:])
        except OSError:
            pass

    def read(self):
        try:
            while True:
                d = self.s.recv(65536)
                if not d:
                    return
                self.buf += self.c.open(d)
                while len(self.buf) >= 32:
                    n = struct.unpack(">I", self.buf[:4])[0]
                    if len(self.buf) < n:
                        break
                    self.answers.append(self.buf[:n])
                    self.buf = self.buf[n:]
        except OSError:
            pass

    def phone(self):
        return Phone(self.phone_end.fileno())


class Session:
    def __init__(self, car, features=("viewAreas", "iAPChannel")):
        self.car, self.host = car, car.host
        self.to_phone, self.commands = None, []
        after = len(car.out)
        self.s = socket.create_connection((self.host, PORT))
        self.r = Rtsp(self.s)
        self.r.request("GET", "/info")
        self.shared = ct.pair(self.r)
        self.first = plistlib.loads(self.r.request("SETUP", "/1", bin_({"timingPort": TIMING, "name": "iPhone", "features": list(features)}))[1])
        self.ev = socket.create_connection((self.host, self.first["eventPort"]))
        self.evc = Cipher2(hkdf(self.shared, "Events-Salt", "Events-Write-Encryption-Key"),
                           hkdf(self.shared, "Events-Salt", "Events-Read-Encryption-Key"))
        threading.Thread(target=self.events, daemon=True).start()
        wait_line(car.out, "up", 5, after)

    def events(self):
        plain = b""
        try:
            while True:
                d = self.ev.recv(65536)
                if not d:
                    return
                while FROZEN.is_set():
                    time.sleep(0.1)
                plain += self.evc.open(d)
                while b"\r\n\r\n" in plain:
                    h, _, rest = plain.partition(b"\r\n\r\n")
                    n = ([int(x.split(":")[1]) for x in h.decode().split("\r\n") if x.lower().startswith("content-length")] or [0])[0]
                    if len(rest) < n:
                        break
                    plain = rest[n:]
                    if not n:
                        continue
                    m = plistlib.loads(rest[:n])
                    if m["type"] == "iAPSendMessage" and self.to_phone:
                        self.to_phone(m["params"]["data"])
                    else:
                        self.commands.append(m["type"])
                    self.ev.sendall(self.evc.seal(b"RTSP/1.0 200 OK\r\nCSeq: 1\r\nContent-Length: 0\r\n\r\n"))
        except OSError:
            pass

    def streams(self, *types):
        d = {110: {"type": 110, "streamConnectionID": 77},
             130: {"type": 130, "seed": SEED, "clientTypeUUID": IAP, "channelID": "x", "controlType": 2, "wantsDedicatedSocket": True},
             131: {"type": 130, "seed": SEED, "clientTypeUUID": "1910A70F-DBC0-4242-AF95-115DB30604E1"}}
        st, body = self.r.request("SETUP", "/1", bin_({"streams": [d[t] for t in types]}))
        check("SETUP of %s" % (types,), st == 200)
        return {x["type"]: x for x in plistlib.loads(body)["streams"]}

    def picture(self, port, sock=None, what="the picture comes"):
        sc = sock or socket.create_connection((self.host, port))
        after = len(self.car.out)
        sps, pps = bytes.fromhex("6764001facd9405005bb01"), bytes.fromhex("68ebecb22c")
        avcc = bytes([1, 0x64, 0, 0x1f, 0xff, 0xe1]) + struct.pack(">H", len(sps)) + sps + b"\1" + struct.pack(">H", len(pps)) + pps
        head = bytearray(128)
        struct.pack_into("<I", head, 0, len(avcc))
        head[4] = 1
        sc.sendall(bytes(head) + avcc)
        nal = b"\x65" + os.urandom(3000)
        payload = struct.pack(">I", len(nal)) + nal
        head = bytearray(128)
        struct.pack_into("<I", head, 0, len(payload) + 16)
        key = hkdf(self.shared, "DataStream-Salt77", "DataStream-Output-Encryption-Key")
        sc.sendall(bytes(head) + ChaCha20Poly1305(key).encrypt(nonce_counter(0), payload, bytes(head)))
        i = wait_line(self.car.out, "picture ", 5, after)
        check(what, self.car.out[i][8:] == "00000001" + nal.hex())
        self.sc = sc

    def close(self):
        for s in (self.ev, self.sc, self.s):
            s.close()


def song(p, title):
    p.send(0x5001, prm(0, prm(1, title.encode() + b"\0") + prm(12, b"Someone\0")) + prm(1, prm(0, b"\1") + prm(1, struct.pack(">I", 5000))))
    end = time.time() + 4
    t = ""
    while time.time() < end and title not in t:
        p.pump(0.05)
        t = open(RAM + "media.state").read() if os.path.exists(RAM + "media.state") else ""
    check("the song for the cluster: %s" % title, title in t)


def part_air():
    car = Car()

    def early():
        return sum("step: " in x and ("connecting to" in x or "checks the car" in x or "joins" in x) for x in car.log)
    bt = car.bluetooth()
    come_up(bt)
    song(bt, "Over Bluetooth")
    for lists in (True, False):
        s = Session(car)
        check("the car takes iAPChannel", s.first["enabledFeatures"] == ["viewAreas", "iAPChannel"])
        steps = early()
        a = Air(s, lists)
        st = s.streams(110, 130)
        check("a port for it, the same one", st[130]["dataPort"] == PORT and st[130]["streamID"] == 1)
        s.picture(st[110]["dataPort"])
        a.connect(st[130]["dataPort"])
        a.go()
        p = a.phone()
        before = sum("CarPlayStartSession" in x for x in car.log)
        come_up(p, True)
        for i in range(10):
            p.pump(0.05)
        check("CarPlay is not started a second time", not any(m == 0x4301 for m, _ in p.messages) and
              before == sum("CarPlayStartSession" in x for x in car.log))
        check("no steps in the status line", steps == early())
        if lists:
            car.bluetooth_off()   # as in the cars: right after the sound links
        song(p, "Over the Wi-Fi %d" % lists)
        time.sleep(1)
        song(p, "Still there %d" % lists)
        p.send(0x4155, prm(0, b"+1555\0") + prm(2, b"\2") + prm(3, b"\1"))
        end = time.time() + 3
        while time.time() < end and not car.has("iap2: call ringing"):
            p.pump(0.1)
        check("a call", car.has("iap2: call ringing"))
        big = b"\1" * 30000
        for i in range(8):        # more than one frame each, and more than fits at once
            p.send(0x4155, prm(9, big))
            p.pump(0.05)
        song(p, "After much data %d" % lists)
        check("each message is answered, with its number", a.answers and all(x[4:8] == b"rply" and x[16:20] == b"\0" * 4 for x in a.answers) and
              [struct.unpack(">Q", x[20:28])[0] for x in a.answers] == list(range(8, 8 + len(a.answers))))
        check("a list is answered with a list", all((len(x) > 32 and plistlib.loads(x[32:]) == {}) if lists else len(x) == 32 for x in a.answers))
        n = len(car.log)
        s.close()
        a.s.close()
        car.logged("the data link over the Wi-Fi is over (ok)", 8, n)
        car.logged("session over", 8, n)
        if lists:                 # the next session: from Bluetooth again
            check("no new Bluetooth link asked for: none is left", not os.path.exists(RAM + "relink"))
            come_up(car.bluetooth())
        else:
            time.sleep(0.3)
            check("the old Bluetooth link is to start anew", os.path.exists(RAM + "relink"))
            os.unlink(RAM + "relink")
    check("names and numbers are not in the log", not any("1555" in x or "Over the" in x for x in car.log))
    car.end()


def part_order():
    car = Car()
    come_up(car.bluetooth())
    s = Session(car)
    a = Air(s, False)
    st = s.streams(110, 130)
    a.connect(st[130]["dataPort"])            # before the picture's, and silent
    time.sleep(0.7)
    sc = socket.create_connection((HOST, PORT))
    time.sleep(0.7)                           # also silent
    check("a control connection next to them is answered", Rtsp(socket.create_connection((HOST, PORT))).request("GET", "/info")[0] == 200)
    check("nothing was guessed", not car.has("the iPhone has connected"))
    s.picture(0, sc, "the picture goes to the picture")
    a.go()
    come_up(a.phone(), True)
    check("and the data link to the data link", car.has("over Wi-Fi: the iPhone has connected"))
    s.close()
    a.s.close()
    time.sleep(1.5)
    s = Session(car)                          # the other way round: the data link speaks first, the picture is silent
    a = Air(s, True)
    st = s.streams(130, 110)
    sc = socket.create_connection((HOST, PORT))
    time.sleep(0.6)
    a.connect(PORT)
    a.go()
    come_up(a.phone(), True)
    s.picture(0, sc, "the silent one was the picture")
    s2 = Session(car)                         # a new session takes over in the middle of it
    a2 = Air(s2, True)
    st = s2.streams(110, 130)
    s2.picture(PORT)
    a2.connect(PORT)
    a2.go()
    p = a2.phone()
    come_up(p, True)
    song(p, "The next session")
    s2.close()
    car.end()


def part_silent():
    car = Car()
    come_up(car.bluetooth())
    s = Session(car)
    a = Air(s, False)
    st = s.streams(110, 130)
    s.picture(PORT)
    a.connect(PORT)
    n = car.logged("goes on over the Wi-Fi")
    car.logged("no identification within 20 s", 25, n)
    n = car.logged("the data link over the Wi-Fi is over (failed)", 5, n)
    car.logged("Bluetooth link to a phone is up", 5, n)
    check("the picture's connection is still there", s.r.request("POST", "/feedback")[0] == 200)
    s.streams(130)                            # once more, and now a wrong key on it
    x = socket.create_connection((HOST, PORT))
    x.sendall(struct.pack("<H", 40) + os.urandom(60))
    time.sleep(1)
    check("a stranger's connection is not taken for it", sum("the iPhone has connected" in y for y in car.log) == 1)
    s.close()
    car.end()


def part_off():
    for what, sound, env, features in (("the setting is off", True, (("NBT_CP_IAP_WIFI", "0"),), ("viewAreas", "iAPChannel")),
                                       ("the sound is the car's Bluetooth", False, (), ("viewAreas", "iAPChannel")),
                                       ("the iPhone does not offer it", True, (), ("viewAreas",))):
        car = Car(sound, env)
        bt = car.bluetooth()
        come_up(bt)
        s = Session(car, features)
        check(what + ": not taken", s.first["enabledFeatures"] == ["viewAreas"] and list(s.streams(130, 110)) == [110])
        s.picture(PORT)
        song(bt, "Bluetooth as before")
        s.close()
        car.end()
    car = Car()
    s = Session(car)
    check("a stream 130 of another kind is not taken", list(s.streams(131, 110)) == [110])
    s.picture(PORT)
    s.close()
    car.end()
    car = Car(True, (("NBT_CP_IAP_WIFI", "2"),))
    s = Session(car)
    a = Air(s, True)
    s.streams(110, 130)
    s.picture(PORT)
    a.connect(PORT)
    a.go()
    come_up(a.phone(), True)
    check("without answers, and without any Bluetooth", not a.answers)
    s.close()
    car.end()


def whole(car):
    """a session with its picture and its data link up"""
    s = Session(car)
    a = Air(s, False)
    s.streams(110, 130)
    s.picture(PORT)
    a.connect(PORT)
    a.go()
    p = a.phone()
    come_up(p, True)
    return s, a, p


def part_back():
    car = Car()
    come_up(car.bluetooth())
    s, a, p = whole(car)
    car.bluetooth_off()
    for i in range(50):
        p.pump(0.1)
    n = len(car.log)
    FROZEN.set()
    time.sleep(1)
    q = car.bluetooth()
    t = time.time()
    while "marker" not in q.seen and time.time() - t < 20:
        q.pump(0.05)
    t = time.time() - t
    check("the new Bluetooth link is served soon", "marker" in q.seen and t < 6)
    print("   after %.1f s" % t)
    check("and not thrown away", not os.path.exists(RAM + "relink"))
    come_up(q, True)
    for i in range(120):                      # longer than it takes until a silent session is given up
        q.pump(0.1)
    check("also not when the old session is over", not os.path.exists(RAM + "relink"))
    check("which was ended at once, not after 10 s", not any("it has left the Wi-Fi" in x for x in car.log[n:]))
    FROZEN.clear()
    for x in (s.ev, s.sc, s.s, a.s):
        x.close()
    # both are there, and the iPhone speaks over the Wi-Fi: nothing changes
    s, a, p = whole(car)
    car.bluetooth_off()
    for i in range(5):
        p.pump(0.1)
    car.bluetooth()
    n = len(car.log)
    for i in range(60):
        p.pump(0.1)
    FROZEN.set()                              # a gap in the Wi-Fi
    time.sleep(4.5)
    FROZEN.clear()
    for i in range(20):
        p.pump(0.1)
    song(p, "With Bluetooth next to it")
    check("the data link stays", not any("the data link over the Wi-Fi is over" in x for x in car.log[n:]))
    s.close()
    car.end()


def part_pause():
    car = Car()
    come_up(car.bluetooth())
    s, a, p = whole(car)
    car.bluetooth_off()
    p.send(0xaa00)                            # the car answers that,
    time.sleep(25)                            # and it acknowledges nothing
    check("the link stays", not car.has("the data link over the Wi-Fi is over"))
    check("and nothing is given up", not car.has("not acknowledged"))
    for i in range(20):
        p.pump(0.1)
    song(p, "After the pause")
    s.close()
    car.end()


def part_teardown():
    car = Car()
    come_up(car.bluetooth())
    s, a, p = whole(car)
    s.r.request("TEARDOWN", "/1", bin_({}))
    time.sleep(0.05)
    s.close()
    a.s.close()
    car.logged("the data link over the Wi-Fi is over (ok)", 8)
    time.sleep(0.5)
    check("the old Bluetooth link is to start anew", os.path.exists(RAM + "relink"))
    os.unlink(RAM + "relink")
    car.bluetooth_off()
    time.sleep(1)
    s = Session(car)
    a = Air(s, False)
    s.streams(110, 130)
    a.connect(PORT)
    time.sleep(0.7)
    a.s.close()                               # closed before a word, and before the picture's has come
    time.sleep(0.3)
    s.picture(PORT)
    s.close()
    car.end()


parts = {"back": part_back, "pause": part_pause, "teardown": part_teardown, "air": part_air, "order": part_order, "silent": part_silent, "off": part_off}
for name in sys.argv[5:] or parts:
    for f in ("media.state", "relink"):
        if os.path.exists(RAM + f):
            os.unlink(RAM + f)
    try:
        parts[name]()
    except BaseException:
        print("--- part %s, nbt-carplay:\n" % name + "\n".join(x[:200] for x in Car.now.log[-45:]))
        raise
print("ALL OK")

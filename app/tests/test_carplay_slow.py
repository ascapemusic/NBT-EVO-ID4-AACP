"""Host test of nbt-carplay with an iPhone that falls behind: the controller's turns are added up while it has not answered,
and an iPhone that reads nothing at all stops neither a new connection nor the next session.

SPDX-License-Identifier: GPL-3.0-only

  python3 tests/test_carplay_slow.py NBT_CARPLAY LINK_HOST
"""
import plistlib
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import os

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import carplay_test as ct
from carplay_test import check, hkdf, Cipher2, Rtsp

CARPLAY, LINK = sys.argv[1:3]
PORT, LINK_PORT = 18084, 18571


class Phone:
    """reads the event connection while .reads, answers while .answers"""

    def __init__(self, clock=False, half=False, asks=None):
        self.reads = self.answers = self.there = True
        self.clock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.clock.bind(("127.0.0.1", 0))
        if clock:
            threading.Thread(target=self.time, daemon=True).start()
        self.s = socket.create_connection(("127.0.0.1", PORT))
        self.r = Rtsp(self.s)
        self.r.request("GET", "/info")
        shared = ct.pair(self.r)
        self.ask = plistlib.dumps({"timingPort": self.clock.getsockname()[1] if clock else 9, "name": "iPhone"}, fmt=plistlib.FMT_BINARY)
        st = plistlib.loads(self.r.request("SETUP", "/1", self.ask)[1])
        if asks:                             # another one, while this one has just become the session
            asks()
        if half:                             # it goes no further than this
            return
        self.ev = socket.socket()
        self.ev.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
        self.ev.connect(("127.0.0.1", st["eventPort"]))
        self.evc = Cipher2(hkdf(shared, "Events-Salt", "Events-Write-Encryption-Key"), hkdf(shared, "Events-Salt", "Events-Read-Encryption-Key"))
        self.hid, self.owed = [], []
        self.lock = threading.Lock()
        threading.Thread(target=self.events, daemon=True).start()

    def time(self):
        """answers the car's clock requests while .there, as iPhones do"""
        while True:
            m, a = self.clock.recvfrom(128)
            if self.there and m[1] == 210:
                now = struct.pack(">II", int(time.time()) + 2208988800, 0)
                self.clock.sendto(bytes([0x80, 211]) + m[2:8] + m[24:32] + now + now, a)

    def answer(self):
        """all that was not answered"""
        with self.lock:
            for n in self.owed:
                self.ev.sendall(self.evc.seal(b"RTSP/1.0 200 OK\r\nCSeq: %d\r\nContent-Length: 0\r\n\r\n" % n))
            self.owed = []

    def events(self):
        plain = b""
        while True:
            if not self.reads:
                time.sleep(0.02)
                continue
            d = self.ev.recv(4096)
            if not d:
                return
            plain += self.evc.open(d)
            while b"\r\n\r\n" in plain:
                h, _, rest = plain.partition(b"\r\n\r\n")
                head = {k.lower(): v.strip() for k, v in (x.split(":", 1) for x in h.decode().split("\r\n")[1:])}
                n = int(head.get("content-length", 0))
                if len(rest) < n:
                    break
                if not n:                    # the answer to one of ours
                    plain = rest
                    continue
                m = plistlib.loads(rest[:n])
                plain = rest[n:]
                if m["type"] == "hidSendReport":
                    self.hid.append((time.time(), m["hidReport"]))
                with self.lock:
                    self.owed.append(int(head["cseq"]))
                if self.answers:
                    self.answer()

    def wheel(self):
        return [struct_i8(r[3]) for _, r in self.hid if len(r) == 4]


def struct_i8(x):
    return x - 256 if x > 127 else x


def until(what, t=3):
    end = time.time() + t
    while time.time() < end:
        if what():
            return True
        time.sleep(0.01)
    return False


def shut(s, t):
    """the car closes it within t seconds"""
    s.settimeout(t)
    try:
        while s.recv(4096):
            pass
        return True
    except ConnectionResetError:
        return True
    except socket.timeout:
        return False


def main():
    d = tempfile.mkdtemp()
    with open(d + "/cfg", "w") as f:
        f.write("ssid=Car\nkey=abcdefgh12345678\nchannel=6\nbt=02:AB:CD:00:07:64\nname=BMW 12345\n")
    link = subprocess.Popen([LINK, str(LINK_PORT)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    log = open(d + "/log", "w+")
    car = subprocess.Popen([CARPLAY, "--cfg", d + "/cfg", "--state", d + "/state", "--dev", d + "/none", "--if", "lo", "--port", str(PORT),
                            "--link-port", str(LINK_PORT)], stdout=log, stderr=subprocess.STDOUT, cwd=d,
                           env=dict(os.environ, NBT_CP_GONE_S="3", NBT_CP_PAIR_S="8"))
    lines = []
    threading.Thread(target=lambda: [lines.append(x) for x in link.stdout], daemon=True).start()

    def said(what):
        return what in open(d + "/log").read()

    def tell(*what):
        link.stdin.write("".join(x + "\n" for x in what))
        link.stdin.flush()
    try:
        check("ready", until(lambda: said("ready, waiting for an iPhone") and said("link: connected"), 5))
        p = Phone()
        check("the session is up", until(lambda: any(x.startswith("up 1") for x in lines)))
        t = time.time()
        tell("turn 1")
        check("a turn goes out at once (%d ms)" % ((p.hid[0][0] - t) * 1000 if until(lambda: p.hid) else -1), p.hid and p.hid[0][0] - t < 0.2)
        until(lambda: len(p.hid) == 2)
        check("one step, then the rest report", p.wheel() == [1, 0])

        p.hid.clear()
        p.answers = False
        for _ in range(60):                  # 1.2 s of quick turning, not one answer
            tell("turn 1")
            time.sleep(0.02)
        check("not answered: 60 turns in %d messages" % len(p.hid), len(p.hid) <= 14)
        p.answers = True
        p.answer()
        check("answered: every turn has arrived", until(lambda: sum(p.wheel()) == 60 and p.wheel()[-1] == 0, 1))
        time.sleep(0.2)
        check("and not one more", sum(p.wheel()) == 60)
        p.answers = False
        p.hid.clear()
        tell(*["turn -1"] * 30)
        time.sleep(0.1)
        tell("key 23 1", "key 23 0")
        check("a key brings the turns before it", until(lambda: [r for _, r in p.hid][-1:] == [b"\0\0\0\0"] and any(r[0] == 1 for _, r in p.hid), 1) and
              sum(p.wheel()) == -30)

        # it reads nothing any more: our side of the connection fills up
        p.reads = False
        time.sleep(0.1)
        tell(*["key 23 %d" % (i & 1) for i in range(20000)])
        time.sleep(1.5)
        t = time.time()
        s = socket.create_connection(("127.0.0.1", PORT))
        st = Rtsp(s).request("GET", "/info")[0]
        check("a new connection is answered (%d ms)" % ((time.time() - t) * 1000), st == 200 and time.time() - t < 1)
        s.close()
        t = time.time()
        q = Phone()
        check("the next session comes up (%d ms)" % ((time.time() - t) * 1000), until(lambda: said("a new session takes over"), 2) and time.time() - t < 4)
        check("the old connection is given up after 20 s", until(lambda: said("event send failed"), 26) and time.time() - t > 12)
        check("and the controller works the new one", until(lambda: q.hid, 3))

        # a device that never paired: neither the session nor a stream, and the session in use stays
        x = Rtsp(socket.create_connection(("127.0.0.1", PORT)))
        for what, ask in (("session", {"timingPort": 9, "name": "iPhone"}), ("stream", {"streams": [{"type": 110, "streamConnectionID": 7}]})):
            before = len([l for l in lines if "SETUP answer" in l or "SETUP streams answer" in l])
            status, body = x.request("SETUP", "/1", plistlib.dumps(ask, fmt=plistlib.FMT_BINARY))
            check("SETUP of a %s without pairing is refused (%d)" % (what, status), status == 403 and not body and
                  before == len([l for l in lines if "SETUP answer" in l or "SETUP streams answer" in l]))
        status, _ = x.request("POST", "/auth-setup", b"\1" + bytes(32))
        check("nor does the Apple chip sign anything for it (%d)" % status, status == 403)
        x.s.close()
        # one that paired but never became the session: no stream, so no microphone either
        x = Rtsp(socket.create_connection(("127.0.0.1", PORT)))
        ct.pair(x)
        status, body = x.request("SETUP", "/1", plistlib.dumps({"streams": [{"type": 100, "audioType": "media", "audioFormat": 0x10000000,
                                 "streamConnectionID": 5, "framesPerPacket": 320, "dataPort": 9}]}, fmt=plistlib.FMT_BINARY))
        check("SETUP of a stream by one that is not the session is refused (%d)" % status, status == 403 and not body)
        x.s.close()
        q.hid.clear()
        tell("turn 1")
        check("and the session in use goes on", until(lambda: q.hid, 3))

        # many connections that say nothing: only so many are kept, and never at the cost of the session in use
        idle = [socket.create_connection(("127.0.0.1", PORT)) for _ in range(20)]
        check("20 idle connections: some refused", until(lambda: said("too many connections"), 3))
        time.sleep(2.5)
        closed = 0
        for x in idle:
            x.settimeout(0.05)
            try:
                closed += x.recv(1) == b""
            except ConnectionResetError:
                closed += 1
            except socket.timeout:
                pass
        check("at most 8 left open (%d closed)" % closed, closed >= 13)
        q.hid.clear()
        tell("turn 1")
        check("the session in use is untouched", until(lambda: q.hid, 3))
        for i in range(12):   # phones that went away without a word, one after the other
            s = socket.create_connection(("127.0.0.1", PORT))
            check("a new phone still gets in (%d)" % i, Rtsp(s).request("GET", "/info")[0] == 200)
            idle.append(s)
            time.sleep(1.1)
        # the iPhone's Wi-Fi is switched off in the middle: it closes nothing and answers nothing any more
        check("one that never answered the clock is left alone", not said("it has left the Wi-Fi"))
        p = Phone(clock=True)
        check("a new session took over: the old one's connection is closed", shut(q.s, 4))
        check("an iPhone that answers the clock", until(lambda: said("clock synchronised"), 5))
        downs = lambda: len([x for x in lines if x.strip() == "down"])
        before = downs()
        t = time.time()                      # two that never pair: one says nothing, one asks again and again
        quiet, busy = [socket.create_connection(("127.0.0.1", PORT)) for _ in range(2)]
        ask, asked = Rtsp(busy), 0
        try:
            while time.time() - t < 12:
                asked += ask.request("GET", "/info")[0] == 200
                time.sleep(0.5)
        except Exception:
            pass
        check("asks but never pairs: closed after %.1f s, %d answers" % (time.time() - t, asked), asked > 8 and 7 < time.time() - t < 11)
        check("says nothing: closed too", shut(quiet, 3))
        check("silent but there: the session stays", not said("it has left the Wi-Fi") and downs() == before)
        t = time.time()
        p.there = p.reads = p.answers = False
        check("gone: the session ends (%.1f s)" % (time.time() - t if until(lambda: said("it has left the Wi-Fi"), 9) else -1), said("it has left the Wi-Fi") and time.time() - t > 2.5)
        check("and the picture goes", until(lambda: downs() == before + 1, 3))
        n = len([x for x in lines if x.startswith("up 1")])
        p = Phone(clock=True)
        check("back again: a new session", until(lambda: len([x for x in lines if x.startswith("up 1")]) > n, 5))
        # the one before is told to end, and is still heard for up to a second: neither its BMW icon nor its SETUP counts any more
        n, old, again = len([x for x in lines if x.startswith("up 1")]), p, []
        leaves = lambda: len([x for x in lines if x.startswith("leave")])
        icon = plistlib.dumps({"type": "requestUI", "params": {}}, fmt=plistlib.FMT_BINARY)
        icon = b"POST /command RTSP/1.0\r\nCSeq: 9\r\nContent-Length: %d\r\n\r\n" % len(icon) + icon
        old.ev.sendall(old.evc.seal(icon))
        check("the BMW icon of the session in use", until(lambda: leaves() == 1))

        def late():
            old.ev.sendall(old.evc.seal(icon))
            time.sleep(0.1)
            again.append(old.r.request("SETUP", "/1", old.ask)[0])
        p = Phone(clock=True, asks=late)
        check("one that was taken over asks again: refused (%s)" % again, again == [403])
        check("the new one is the session", until(lambda: len([x for x in lines if x.startswith("up 1")]) > n, 5) and shut(old.s, 4))
        time.sleep(1.5)
        p.hid.clear()
        tell("turn 1")
        check("and stays", until(lambda: p.hid, 3))
        check("the old one's BMW icon did nothing", leaves() == 1)
        check("the session's own SETUP once more is answered", p.r.request("SETUP", "/1", p.ask)[0] == 200)
        p.hid.clear()
        tell("turn 1")
        check("and changes nothing", until(lambda: p.hid, 3))
        # an iPhone that comes again and again within a second: the last one still gets its picture
        n = len([x for x in lines if x.startswith("up 1")])
        halves = [Phone(half=True) for _ in range(5)]
        p = Phone(clock=True)
        st, body = p.r.request("SETUP", "/1", plistlib.dumps({"streams": [{"type": 110, "streamConnectionID": 7}]}, fmt=plistlib.FMT_BINARY))
        check("the sixth in a row has a place for the picture", st == 200 and [x["type"] for x in plistlib.loads(body)["streams"]] == [110])
        check("and is the session", until(lambda: len([x for x in lines if x.startswith("up 1")]) > n, 5))
        # another takes over but leaves before its event connection is there: the picture of the one before must not stay for good
        for how in ("closes", "says nothing more"):
            n, before = len([x for x in lines if x.startswith("up 1")]), downs()
            h = Phone(half=True)
            check("half a session takes over", shut(p.s, 4))
            t = time.time()
            if how == "closes":
                h.s.close()
            check("it %s: the picture goes (%.1f s)" % (how, time.time() - t if until(lambda: downs() > before, 32) else -1), downs() == before + 1)
            p = Phone(clock=True)
            check("and the next session comes up", until(lambda: len([x for x in lines if x.startswith("up 1")]) > n, 5))
        # the same with the next one at once: its event connection comes while the half one still waits for its own
        for i in range(3):
            n, h = len([x for x in lines if x.startswith("up 1")]), Phone(half=True)
            p = Phone(clock=True)
            check("the next one straight after half a session (%d)" % i, until(lambda: len([x for x in lines if x.startswith("up 1")]) > n, 5))
        # the place for the event connection is the iPhone's: another device on the hotspot does not get it
        n, h = len([x for x in lines if x.startswith("up 1")]), Phone(half=True)
        stranger = socket.create_connection(("127.0.0.1", PORT), source_address=("127.0.0.9", 0))
        time.sleep(0.5)
        check("another device in the place of the event connection: no session from it", len([x for x in lines if x.startswith("up 1")]) == n)
        stranger.close()
        p = Phone(clock=True)
        check("and the next session comes up", until(lambda: len([x for x in lines if x.startswith("up 1")]) > n, 5))
        # an iPhone that goes on asking on the control connection but takes no answer
        h = Phone(clock=True)
        shut(p.s, 4)
        h.s.setblocking(False)
        t, full = time.time(), 0
        owed = b""
        while time.time() - t < 45:
            try:
                if not owed:
                    h.r.cseq += 1
                    owed = h.r.cipher.seal(b"GET /info RTSP/1.0\r\nCSeq: %d\r\nContent-Length: 0\r\n\r\n" % h.r.cseq)
                owed = owed[h.s.send(owed):]
            except BlockingIOError:
                full = 1
                time.sleep(0.05)
            except OSError:
                break
        check("takes no answer: closed after %.1f s" % (time.time() - t), full and time.time() - t < 40 and said("the answer could not be sent"))
        p = Phone(clock=True)
        time.sleep(5)
        check("which stays", open(d + "/log").read().count("it has left the Wi-Fi") == 2)
        car.terminate()
        check("ends when told", car.wait(12) == 0)
    except BaseException:
        log.seek(0)
        print("--- nbt-carplay:\n" + "".join(x[:200] for x in log.readlines()[-50:]))
        raise
    finally:
        car.kill()
        link.kill()
    print("ALL OK")


main()

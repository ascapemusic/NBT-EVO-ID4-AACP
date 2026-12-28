"""Host test: the USB Wi-Fi stick from end to end. The real nbt-wifi with a stick and a phone of tests/wifi/fake_stick.c, the
real nbt-carplay --stick, the real nbt-aad end of the CarPlay link, and a stand-in for nbt-aad's Android Auto port. The phone is
this PC's kernel behind a tap: WPA2, DHCP, then Android Auto and CarPlay over the air at the same time; then it goes out of range,
the stick is pulled out and comes back.

SPDX-License-Identifier: GPL-3.0-only

  python3 tests/test_wifi_air.py NBT_WIFI NBT_CARPLAY LINK_HOST FIRMWARE_FOLDER RAM_PREFIX     (as root of a network of its own)
"""
import os
import pty
import signal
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
import test_carplay_wireless as cw
from test_carplay_wireless import Phone, carplay, check, lines, params, prm, wait_line

TAP, PHONE, CAR = "phone0", bytes.fromhex("5aaabbccddee"), bytes.fromhex("021122334455")
US, IT = "192.168.105.1", "192.168.105.10"


def until(what, f, t=10):
    end = time.time() + t
    while time.time() < end:
        if f():
            check(what, True)
            return
        time.sleep(0.05)
    check(what, False)


def csum(b):
    s = sum(struct.unpack(">%dH" % (len(b) // 2), b))
    while s >> 16:
        s = (s & 0xffff) + (s >> 16)
    return s ^ 0xffff


def dhcp(raw, kind, want=None):
    """one DHCP question over the air: the answer's type and address"""
    o = b"\x35\x01" + bytes([kind]) + (b"\x32\x04" + socket.inet_aton(want) + b"\x36\x04" + socket.inet_aton(US) if want else b"") + b"\xff"
    b = struct.pack(">BBBB4sHH16s16s", 1, 1, 6, 0, b"abcd", 0, 0, b"", PHONE) + bytes(192) + b"\x63\x82\x53\x63" + o
    u = struct.pack(">HHHH", 68, 67, 8 + len(b), 0) + b
    i = struct.pack(">BBHHHBBH4s4s", 0x45, 0, 20 + len(u), 1, 0, 64, 17, 0, b"\0" * 4, b"\xff" * 4)
    raw.send(b"\xff" * 6 + PHONE + b"\x08\x00" + i[:10] + struct.pack(">H", csum(i)) + i[12:] + u)
    end = time.time() + 3
    while time.time() < end:
        try:
            f = raw.recv(2000)
        except socket.timeout:
            break
        if f[:6] in (PHONE, b"\xff" * 6) and f[23] == 17 and f[34:38] == b"\0\x43\0\x44" and f[46:50] == b"abcd":
            return f[284], socket.inet_ntoa(f[58:62])
    return None, None


class Aad:
    """nbt-aad's Android Auto port: on 127.0.0.1, sends back what comes"""

    def __init__(self):
        self.s = socket.create_server(("127.0.0.1", 8100))
        self.conns, self.from_ = [], []
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        while True:
            c, a = self.s.accept()
            self.from_.append(a[0])
            self.conns.append(c)
            threading.Thread(target=self.echo, args=(c,), daemon=True).start()

    def echo(self, c):
        try:
            while True:
                b = c.recv(65536)
                if not b:
                    break
                c.sendall(b)
        except OSError:
            pass
        self.conns.remove(c)
        c.close()


def echo(n, what, port=8100):
    s = socket.create_connection((US, port), 10)
    s.settimeout(20)
    data, got = os.urandom(n), b""
    threading.Thread(target=s.sendall, args=(data,), daemon=True).start()
    t = time.time()
    while len(got) < n:
        b = s.recv(65536)
        if not b:
            break
        got += b
    check("%s (%.1f s)" % (what, time.time() - t), got == data)
    return s


def ended(s, t):
    s.settimeout(t)
    try:
        while s.recv(65536):
            pass
        return "closed"
    except socket.timeout:
        return "nothing"
    except OSError:
        return "reset"


def main():
    wifi_bin, cp_bin, link_bin, fw, ram = sys.argv[1:6]
    d = tempfile.mkdtemp()
    air, plug = d + "/air", d + "/plug"
    os.mkdir(air)
    os.mkdir(plug)
    os.symlink(os.path.abspath(fw), plug + "/wifi")
    ap, psk = os.environ["AP_FILE"], plug + "/wifi.psk"
    cfg, node, nav = d + "/cp.cfg", d + "/nbtcp0", d + "/nav.state"
    subprocess.check_call(["ip", "tuntap", "add", "dev", TAP, "mode", "tap"])
    subprocess.check_call(["ip", "link", "set", TAP, "address", PHONE.hex(":"), "up"])
    raw = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(3))
    raw.bind((TAP, 0))
    raw.settimeout(1)
    switch = lambda n, on=True: open(air + "/" + n, "w").close() if on else os.unlink(air + "/" + n)
    logs, procs, out = [], [], []

    def start(cmd, log, **kw):
        p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=d, **kw)
        threading.Thread(target=lines, args=(p, log), daemon=True).start()
        procs.append(p)
        return p

    def wifi():
        wl = []
        logs.append(wl)
        return start([wifi_bin, "--dir", plug], wl, env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0", FAKE_AIR=air, FAKE_TAP=TAP, FAKE_KEY_FILE=psk)), wl
    has = lambda log, w, n=1: sum(w in x for x in log) >= n

    def said(log, w, n=1):          # as has(); the thread that reads the log may be a moment behind
        end = time.time() + 2
        while not has(log, w, n) and time.time() < end:
            time.sleep(0.02)
        return has(log, w, n)
    network = lambda: os.path.exists(ap) and open(ap).read().endswith("end\n")
    link = start([link_bin, "18569"], out, stdin=subprocess.PIPE)
    log = []
    with open(cfg, "w") as f:      # as `--id4-bt carplay` writes it for a stick
        f.write("bt=02:AB:CD:00:07:64\nname=BMW 12345\n")
    car = start([cp_bin, "--stick", "--cfg", cfg, "--state", d + "/state", "--dev", node, "--link-port", "18569", "--nav", nav], log)
    try:
        # ---- no stick, then one ----
        until("nbt-carplay waits for nbt-wifi", lambda: has(log, "waiting for nbt-wifi (127.0.0.1:30571)"))
        w, wl = wifi()
        until("and finds it", lambda: has(log, "connected to nbt-wifi") and has(wl, "link: nbt-carplay connected"))
        until("no stick: both wait", lambda: has(wl, "waiting for a stick") and has(log, "waiting for the USB Wi-Fi stick's network"))
        check("no network without a stick", not os.path.exists(ap))
        check("odd addresses", said(wl, "reading numbers at odd addresses: allowed"))
        t0 = time.time()
        switch("plugged")
        until("plugged in: the network is up", network, 15)
        check("not before BMW's media launcher is done with it (%.1f s)" % (time.time() - t0), time.time() - t0 > 4.5)
        key = open(psk).read().strip()
        text = open(ap).read().split("\n")
        ssid = text[0][5:]
        check("what the phones get: %s" % text[0], text[1:] == ["key=" + key, "channel=36", "bssid=" + CAR.hex(":"), "end", ""]
              and len(key) == 16 and ssid.startswith("NBT Wi-Fi ") and os.stat(ap).st_mode & 0o777 == 0o600)
        # ---- the phone joins ----
        switch("phone")
        until("WPA2", lambda: has(wl, "joined, handshake done"))
        check("DHCP offer", dhcp(raw, 1) == (2, IT))
        check("DHCP lease", dhcp(raw, 3, IT) == (5, IT))
        subprocess.check_call(["ip", "addr", "add", IT + "/24", "dev", TAP])
        until("nbt-carplay hears of it", lambda: has(log, "DHCP gave the iPhone " + IT))
        p = subprocess.run(["ping", "-c", "3", "-i", "0.3", "-W", "2", US], capture_output=True, text=True)
        check("ping: one answer each", " 3 received" in p.stdout and "duplicates" not in p.stdout)
        # ---- Android Auto ----
        s = socket.create_connection((US, 8100), 5)
        check("Android Auto while nbt-aad does not listen: closed", ended(s, 5) != "nothing" and
              said(wl, "nbt-aad does not listen on 127.0.0.1:8100"))
        aad = Aad()
        a1 = echo(6 << 20, "Android Auto: 6 MB there and back")
        check("nbt-aad sees 127.0.0.1", aad.from_ == ["127.0.0.1"])
        a2 = echo(100000, "a second connection next to it")
        aad.conns[1].shutdown(socket.SHUT_RDWR)
        check("nbt-aad ends it: the phone sees that", ended(a2, 3) == "closed")
        a2.close()
        a1.sendall(b"still")
        a1.settimeout(3)
        check("the first goes on", a1.recv(10) == b"still")
        a1.close()
        until("the phone ends it: nbt-aad sees that", lambda: not aad.conns, 3)
        check("in the log", said(wl, "handed to nbt-aad", 2) and said(wl, "connection over (nbt-aad closed it)") and
              said(wl, "connection over (the phone closed it): 6"))
        try:
            socket.create_connection((US, 5555), 3)
            refused = False
        except ConnectionRefusedError:
            refused = True
        check("any other port is refused", refused)
        # ---- CarPlay, over Bluetooth to the network ----

        def bluetooth():
            master, slave = pty.openpty()
            tty.setraw(slave)
            if os.path.islink(node):
                os.unlink(node)
            os.symlink(os.ttyname(slave), node)
            p = Phone(master)
            p.forget = 0
            end = time.time() + 15
            while "marker" not in p.seen and time.time() < end:
                p.pump(0.2)
            os.write(master, b"\xff\x55\x02\x00\xee\x10")
            while p.rx is None and time.time() < end:
                p.pump(0.1)
            p.send(0x1d00)
            ident = dict(params(p.wait(0x1d01)))
            check("identification: the network's name", dict(params(ident[24]))[1] == ssid.encode() + b"\0")
            p.send(0x1d02)
            p.send(0xaa00)
            p.wait(0xaa01)
            p.send(0xaa02, prm(0, bytes(range(20))))
            p.wait(0xaa03)
            p.send(0xaa05)
            p.send(0x5702)
            w = dict(params(p.wait(0x5703)))
            check("the network for the iPhone", w[1] == ssid.encode() + b"\0" and w[2] == key.encode() + b"\0" and w[4] == b"\x24")
            t = time.time()
            p.send(0x4300, prm(1, prm(0, b"\1")))
            return p, master, slave, t

        def start_session(p, t=20):
            st = dict(params(p.wait(0x4301, t)))
            g = dict(params(st[1]))
            check("CarPlayStartSession", g[0] == ssid.encode() + b"\0" and g[1] == key.encode() + b"\0" and g[2] == b"\x24" and
                  g[3] == US.encode() + b"\0" and struct.unpack(">I", st[2])[0] == 7000)
        p, m1, s1, t0 = bluetooth()
        start_session(p)
        check("held until the iPhone is heard on the Wi-Fi, and 2 s (%.1f s)" % (time.time() - t0), 1.8 < time.time() - t0 < 6)
        check("... and it was", said(log, "the iPhone is on the stick's Wi-Fi"))
        clock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)     # the timing port of cw.carplay's SETUP
        clock.bind((IT, 9))
        clock.settimeout(5)
        busy = threading.Thread(target=echo, args=(4 << 20, "Android Auto's port at the same time: 4 MB"))
        busy.start()
        first = carplay(US, 7000, link, out, "over the stick: ", one=False)
        busy.join()
        q, a = clock.recvfrom(100)
        check("UDP, as the sound uses it: the car asks for the time", a[0] == US and len(q) == 32 and q[1] & 0x7f == 82)
        clock.sendto(q[:24] + b"\x11\x22\x33\x44\x55\x66\x77\x88", a)
        while len(q) != 32 or q[1] & 0x7f != 83:
            q, b = clock.recvfrom(100)
        check("... and answers", b == a and q[8:16] == b"\x11\x22\x33\x44\x55\x66\x77\x88")
        clock.close()
        os.close(m1)
        os.close(s1)
        # ---- out of range ----
        n = len(out)
        check("CarPlay goes on without Bluetooth", "down" not in out)
        switch("phone", False)
        t0 = time.time()
        wait_line(out, "down", 20, n)
        check("out of range: the session is over (%.0f s)" % (time.time() - t0), 8 < time.time() - t0 < 16 and
              said(log, "nothing heard from the iPhone for 10 s"))
        switch("phone")
        check("back: its old connection is reset", ended(first[0], 15) == "reset" and said(log, "of the session before reset"))
        for x in first:
            x.close()
        carplay.after = len(out)
        until("in the log: joined again", lambda: has(wl, "joined, handshake done", 2))
        # ---- an iPhone that joins late; then the stick is pulled out ----
        switch("phone", False)
        time.sleep(1)
        p, m1, s1, t0 = bluetooth()
        end = time.time() + 5
        while time.time() < end:
            p.pump(0.2)
        check("not on the Wi-Fi yet: nothing sent", not any(x[0] == 0x4301 for x in p.messages))
        switch("phone")
        start_session(p)
        check("sent once it is there (%.1f s)" % (time.time() - t0), 6 < time.time() - t0 < 14)
        second = carplay(US, 7000, link, out, "again: ", one=False)
        aa = echo(1000, "Android Auto next to it")
        n = len(out)
        switch("plugged", False)
        t0 = time.time()
        wait_line(out, "down", 6, n)
        until("pulled out: CarPlay ends at once (%.1f s), the Bluetooth helper is told" % (time.time() - t0),
              lambda: has(log, "the stick was unplugged") and not os.path.exists(ap))
        until("nbt-aad sees Android Auto's end", lambda: not aad.conns, 3)
        check("nbt-wifi ends, for a fresh start with the USB stack", w.wait(5) == 1)
        until("nbt-carplay's Bluetooth part ends", lambda: has(log, "Bluetooth part over", 2), 10)
        until("... and it asks for a new link", lambda: os.path.exists(ram + "relink"), 5)
        os.unlink(ram + "relink")
        for x in second + (aa,):
            x.close()
        os.close(m1)
        os.close(s1)
        # ---- plugged in again, as aa.sh starts nbt-wifi again ----
        carplay.after = len(out)
        w, wl = wifi()
        switch("plugged")
        until("again in: the same network", lambda: network() and open(ap).read().split("\n")[:2] == text[:2], 15)
        until("the phone comes back by itself", lambda: has(wl, "joined, handshake done"))
        until("with the address it has, unasked", lambda: subprocess.run(["ping", "-c", "1", "-W", "1", US],
                                                                        capture_output=True).returncode == 0)
        p, m1, s1, t0 = bluetooth()
        start_session(p)
        third = carplay(US, 7000, link, out, "after plugging in again: ", one=False)
        aa = echo(1 << 20, "Android Auto after it")
        # ---- the ends ----
        car.send_signal(signal.SIGTERM)
        check("nbt-carplay ends when told", car.wait(8) == 0)
        check("the iPhone's connections are reset", ended(third[0], 5) == "reset")
        aa.sendall(b"goes on")
        aa.settimeout(3)
        check("Android Auto is not touched", aa.recv(10) == b"goes on")
        w.send_signal(signal.SIGTERM)
        check("nbt-wifi ends when told", w.wait(8) == 0 and not os.path.exists(ap))
        check("the password is in no log", not any(key in x for y in logs + [log] for x in y))
    except BaseException:
        print("--- nbt-aad:\n" + "\n".join(x[:150] for x in out[-10:]) + "\n--- nbt-wifi:\n" + "\n".join(logs[-1][-50:]) +
              "\n--- nbt-carplay:\n" + "\n".join(log[-50:]))
        raise
    finally:
        for x in procs:
            x.kill()
    print("ALL OK")


if __name__ == "__main__":
    main()

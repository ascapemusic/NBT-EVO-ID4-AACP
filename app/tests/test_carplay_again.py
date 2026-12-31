"""Host test of what one CarPlay session leaves to the next, against test_airplay_host with the cable program's watch thread:
the next one connects while the last still ends, a session that ended in a call, and one taken over with Siri at work.

SPDX-License-Identifier: GPL-3.0-only

  python3 tests/test_carplay_again.py AIRPLAY_HOST STATE_DIR DUMP_FILE INPUT_FIFO AUDIO_DIR RAM_PREFIX
"""
import os
import plistlib
import socket
import subprocess
import sys
import threading
import time

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import carplay_test as ct
from carplay_test import check, hkdf, Cipher2, Rtsp

PORT = 7000


def binary(d):
    return plistlib.dumps(d, fmt=plistlib.FMT_BINARY)


class Phone:
    """connected and paired; setup() makes it the session"""

    def __init__(self):
        self.s = socket.create_connection(("127.0.0.1", PORT))
        self.r = Rtsp(self.s)
        self.shared = ct.pair(self.r)
        self.got, self.ev = [], None

    def setup(self):
        st = plistlib.loads(self.r.request("SETUP", "/1", binary({"timingPort": 9, "name": "iPhone"}))[1])
        self.ev = socket.create_connection(("127.0.0.1", st["eventPort"]))
        self.evc = Cipher2(hkdf(self.shared, "Events-Salt", "Events-Write-Encryption-Key"), hkdf(self.shared, "Events-Salt", "Events-Read-Encryption-Key"))
        threading.Thread(target=self.events, daemon=True).start()

    def events(self):
        plain = b""
        while True:
            try:
                d = self.ev.recv(4096)
            except OSError:
                return
            if not d:
                return
            plain += self.evc.open(d)
            while b"\r\n\r\n" in plain:
                h, _, rest = plain.partition(b"\r\n\r\n")
                n = int([x for x in h.decode().split("\r\n") if x.lower().startswith("content-length")][0].split(":")[1])
                if len(rest) < n:
                    break
                if n:
                    self.got.append(plistlib.loads(rest[:n]))
                plain = rest[n:]

    def modes(self, call=False, siri=False):
        b = binary({"type": "modesChanged", "params": {"resources": [{"resourceID": 1, "entity": 1}], "appStates": [
            {"appStateID": 2, "entity": 1 if call else 0}, {"appStateID": 1, "speechMode": 1 if siri else -1}]}})
        self.ev.sendall(self.evc.seal(b"POST /command RTSP/1.0\r\nCSeq: 9\r\nContent-Length: %d\r\n\r\n" % len(b) + b))

    def close(self):
        for x in (self.s, self.ev):
            x.shutdown(socket.SHUT_RDWR)
            x.close()


def main():
    log = []
    keys, voice = sys.argv[4], sys.argv[6] + "voice"
    car = subprocess.Popen(sys.argv[1:6] + ["watch"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    threading.Thread(target=lambda: [log.append(x) for x in car.stdout], daemon=True).start()

    def until(what, t=5):
        end = time.time() + t
        while time.time() < end:
            if what():
                return True
            time.sleep(0.02)
        return False

    def count(what):
        return sum(what in x for x in log)
    try:
        check("ready", until(lambda: count("listening on port")))
        a = Phone()
        a.setup()
        a.modes(siri=True)
        check("Siri at work", until(lambda: os.path.exists(voice)))
        b = Phone()
        b.setup()
        check("taken over: not the next one's Siri", until(lambda: count("a new session takes over")) and until(lambda: not os.path.exists(voice), 0.5))

        # play / pause in a call, and the session ends in it: that "play" is not for the next one
        b.r.request("SETUP", "/1", binary({"streams": [{"type": 100, "audioType": "telephony", "audioFormat": 0x10, "streamConnectionID": 5}]}))
        b.modes(call=True)
        time.sleep(0.3)
        with open(keys, "w") as f:
            f.write("K 85 1\nK 85 0\n")
        check("play / pause in the call is kept", until(lambda: count("kept until it is over")))
        n = count("session over")
        b.close()
        check("the session ends in the call", until(lambda: count("session over") > n))
        c = Phone()
        c.setup()
        c.modes()
        time.sleep(2.5)
        keyed = [x for x in c.got if x.get("type") == "hidSendReport"]
        check("the next one is not told to play (%d)" % len(keyed), not keyed and not count("the call is over"))

        # by cable the program ends 15 s after a session that no other followed; this one connects while the last still ends
        n = count("session over")
        c.close()
        d = Phone()
        check("the last one is over, the next has not asked yet", until(lambda: count("session over") > n))
        time.sleep(0.5)
        d.setup()
        t = time.time()
        until(lambda: car.poll() is not None, 17)
        check("the next one stays (%.0f s)" % (time.time() - t), car.poll() is None and not count("this run ends"))
        d.close()
        t = time.time()
        check("and 15 s after its end the program ends (%.0f s)" % (time.time() - t if until(lambda: car.poll() is not None, 22) else -1), count("this run ends") == 1 and time.time() - t > 14)
        check("no sanitizer report", car.returncode == 0 and not count("runtime error") and not count("Sanitizer"))
    except BaseException:
        print("--- nbt-carplay:\n" + "".join(x[:200] for x in log[-40:]))
        raise
    finally:
        car.kill()
    print("ALL OK")


main()

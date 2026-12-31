// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The video focus against a scripted phone: nothing goes out on the video channel before the phone has set it up, and the
// setup is answered with what holds then. Built with stub_cryptor.hpp (tests/Makefile): the frames are plain text here.
#include "aa_session.hpp"
#include <assert.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>
using namespace nbt;

static std::string bytes(const uint8_t* p, size_t n) {
    std::string o;
    char b[4];
    for (size_t i = 0; i < n; ++i) { snprintf(b, sizeof b, "%02x", p[i]); o += b; }
    return o;
}
// The session's next frame in hex, "-" when there is none within waitMs.
static std::string next(int fd, int waitMs) {
    uint8_t b[300];
    size_t got = 0, want = 4;
    while (got < want) {
        struct pollfd pf = { fd, POLLIN, 0 };
        if (poll(&pf, 1, got ? 1000 : waitMs) <= 0) { assert(!got); return "-"; }
        const ssize_t r = read(fd, b + got, want - got);
        assert(r > 0);
        got += (size_t)r;
        if (got == 4) want = 4 + (size_t)(b[2] << 8 | b[3]);
        assert(want <= sizeof b);
    }
    return bytes(b, got);
}
static void say(int fd, uint8_t channel, uint8_t id0, uint8_t id1) {
    const uint8_t f[6] = { channel, 0x0B, 0, 2, id0, id1 };
    assert(write(fd, f, sizeof f) == (ssize_t)sizeof f);
}
static int phone(AASession& s) {
    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0 && s.start(sv[0]));
    assert(next(sv[1], 2000).size() == 24);   // VersionRequest
    return sv[1];
}

static const char* const kSetup = "060b0008" "80030802" "10081800";
static const char* const kFocused = "060b0006" "80080801" "1000";     // the answer to the setup
static const char* const kNative = "060b0006" "80080802" "1001";
static const char* const kFocusedNow = "060b0006" "80080801" "1001";  // later, unasked

int main() {
    alarm(30);
    signal(SIGPIPE, SIG_IGN);
    AASession s;

    int p = phone(s);
    say(p, 6, 0x80, 0x00);
    const std::string setup = next(p, 2000);
    printf("nothing in the way: %s", setup.c_str());
    assert(setup.substr(0, 16) == std::string(kSetup).substr(0, 16));
    assert(next(p, 2000) == kFocused && next(p, 300) == "-");
    s.postVideoFocus(false);
    assert(next(p, 2000) == kNative);
    s.postVideoFocus(true);
    assert(next(p, 2000) == kFocusedNow);
    s.stop();
    close(p);
    printf(", ok\n");

    // iDrive has the screen when the phone comes.
    p = phone(s);
    s.postVideoFocus(false);
    assert(next(p, 1300) == "-");             // no such channel yet
    say(p, 6, 0x80, 0x00);
    assert(next(p, 2000) == setup);
    assert(next(p, 2000) == kNative && next(p, 300) == "-");
    s.postVideoFocus(true);                   // the way back
    assert(next(p, 2000) == kFocusedNow);
    s.stop();
    close(p);
    printf("iDrive has the screen at the start: ok\n");

    // It was only for a moment, before the phone had its channel: as if nothing had been in the way. The session before does not count.
    p = phone(s);
    s.postVideoFocus(false);
    s.postVideoFocus(true);
    assert(next(p, 300) == "-");
    say(p, 6, 0x80, 0x00);
    assert(next(p, 2000) == setup && next(p, 2000) == kFocused && next(p, 300) == "-");
    s.postVideoFocus(false);
    assert(next(p, 2000) == kNative);
    s.stop();
    close(p);
    p = phone(s);
    say(p, 6, 0x80, 0x00);
    assert(next(p, 2000) == setup && next(p, 2000) == kFocused);
    s.stop();
    close(p);
    printf("only for a moment, and the next session: ok\n");

    // A phone that never sets the video channel up: everything else goes on.
    p = phone(s);
    s.postVideoFocus(false);
    say(p, 7, 0x80, 0x02);
    assert(next(p, 2000) == "070b0004" "80030800");
    s.postKeyEvent(3, true);
    const std::string key = next(p, 2000);
    assert(key.substr(0, 4) == "070b" && key.substr(8, 4) == "8001");
    s.postVideoFocus(true);
    assert(next(p, 1300) == "-" && s.isActive());
    s.stop();
    close(p);
    printf("no video channel: ok\ntest_session_focus OK\n");
    return 0;
}

// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test for the Assistant's microphone: the loudness and the change of rate alone, then a phone on a socket that opens
// and closes the microphone, with a pretend sound library (fake_a2i.c: a tone of 440 Hz, 4 channels at 22050 Hz).
#include "aa_mic.hpp"
#include "aa_session.hpp"

#include <assert.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <vector>

using namespace nbt;

static uint32_t testNowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

static void testGain() {
    MicGain g;
    assert(g.next(0) == 4.0f && g.next(100) == 4.0f);       // silence and noise change nothing
    for (int i = 0; i < 400; ++i) g.next(1000);
    assert(g.gain() > 10.5f && g.gain() <= 11.0f);          // quiet speech is brought up to the target
    assert(g.next(20000) * 20000 < 32767);                  // a shout: down at once, nothing is cut off
    MicGain silent;
    for (int i = 0; i < 1000; ++i) silent.next(130);
    assert(silent.gain() <= 16.0f);
    MicGain loud;
    for (int i = 0; i < 10; ++i) loud.next(32767);
    assert(loud.gain() == 1.0f);
    MicGain fixed(6);
    assert(fixed.next(30000) == 6.0f && fixed.next(10) == 6.0f);
}

static void testResampler() {
    // One second, whatever the size of the pieces it comes in, and channels 2 and 3 are not heard.
    MicResampler r(22050, 4);
    std::vector<int16_t> in(22050 * 4), out;
    for (int i = 0; i < 22050; ++i) {
        const int v = (int)(8000 * sin(i * 2 * M_PI * 440 / 22050));
        in[i * 4] = in[i * 4 + 1] = (int16_t)v;
        in[i * 4 + 2] = in[i * 4 + 3] = 30000;
    }
    for (size_t at = 0; at < 22050;) {
        size_t frames = 256 + at % 7;
        if (at + frames > 22050) frames = 22050 - at;
        std::vector<int16_t> piece(frames * 16000 / 22050 + 2);
        piece.resize(r.run(&in[at * 4], frames, &piece[0]));
        out.insert(out.end(), piece.begin(), piece.end());
        at += frames;
    }
    assert(out.size() >= 15999 && out.size() <= 16001);
    int crossings = 0;
    for (size_t i = 1; i < out.size(); ++i) {
        if (out[i - 1] < 0 && out[i] >= 0) ++crossings;
        assert(abs(out[i]) <= 8000);
    }
    assert(crossings >= 439 && crossings <= 441);
}

struct Phone {
    int fd;
    std::vector<int16_t> heard;
    unsigned messages;
    bool answered;
    // Reads for ms; what comes on channel 14 is kept.
    void listen(int ms) {
        const uint32_t end = testNowMs() + (uint32_t)ms;
        while ((int)(end - testNowMs()) > 0) {
            struct pollfd p = { fd, POLLIN, 0 };
            if (poll(&p, 1, (int)(end - testNowMs())) <= 0) return;
            uint8_t h[4];
            assert(recv(fd, h, 4, MSG_WAITALL) == 4);
            std::vector<uint8_t> b((size_t)(h[2] << 8 | h[3]));
            if (!b.empty()) assert(recv(fd, &b[0], b.size(), MSG_WAITALL) == (ssize_t)b.size());
            if (h[0] != 14 || b.size() < 2) continue;
            if (b[0] == 0x80 && b[1] == 0x06) { answered = true; continue; }
            assert(b[0] == 0 && b[1] == 0 && b.size() == 10 + 512);        // time stamp, 256 samples
            ++messages;
            for (size_t i = 10; i + 1 < b.size(); i += 2) heard.push_back((int16_t)(b[i] | b[i + 1] << 8));
        }
    }
    void ask(bool open) {      // AVInputOpenRequest {open=1}, not encrypted
        const uint8_t m[] = { 14, 0x03, 0, 4, 0x80, 0x05, 0x08, (uint8_t)(open ? 1 : 0) };
        assert(write(fd, m, sizeof(m)) == (ssize_t)sizeof(m));
    }
};

static std::string g_dir;
static void put(const char* name, const char* text) {
    FILE* f = fopen((g_dir + "/" + name).c_str(), "w");
    assert(f && fputs(text, f) >= 0);
    fclose(f);
}
static int count(const char* line) {
    FILE* f = fopen((g_dir + "/log").c_str(), "r");
    if (!f) return 0;
    char b[200];
    int n = 0;
    while (fgets(b, sizeof(b), f)) if (!strncmp(b, line, strlen(line))) ++n;
    fclose(f);
    return n;
}
static int peak(const std::vector<int16_t>& v) {
    int p = 0;
    for (size_t i = 0; i < v.size(); ++i) if (abs(v[i]) > p) p = abs(v[i]);
    return p;
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    testGain();
    testResampler();

    char dir[] = "/tmp/aa_mic_XXXXXX";
    assert(mkdtemp(dir));
    g_dir = dir;
    setenv("A2I_DIR", dir, 1);
    setenv("NBT_RX_TIMEOUT_S", "0", 1);
    put("mic", "1000");

    AASession session;
    setenv("NBT_MIC", "0", 1);
    assert(!mic::start(session));
    unsetenv("NBT_MIC");
    assert(mic::start(session));
    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    assert(session.start(sv[0]));
    Phone phone = { sv[1], std::vector<int16_t>(), 0, false };

    phone.listen(400);
    assert(!phone.messages && !count("open"));               // nobody listens before the phone asks
    phone.ask(true);
    phone.listen(1500);
    assert(phone.answered && phone.messages > 70 && phone.messages < 110);     // 62 a second
    assert(peak(phone.heard) > 3900 && peak(phone.heard) < 12000);              // 1000 from the car, made louder
    phone.ask(false);
    phone.listen(500);
    assert(count("open") == 1 && count("close") == 1);
    const unsigned before = phone.messages;
    phone.listen(300);
    assert(phone.messages == before);

    // The car's own phone has the microphone at first, then takes it away in the middle: opened again both times.
    put("mic-refuse", "");
    phone.ask(true);
    phone.listen(1800);
    assert(phone.messages > before + 30);
    put("mic-lost", "");
    phone.listen(1000);
    phone.heard.clear();
    phone.listen(1500);
    assert(phone.heard.size() > 5000);

    // The connection goes away with it open: closed.
    close(sv[1]);
    for (int i = 0; i < 100 && count("close") < count("open"); ++i) usleep(20000);
    assert(count("open") == 3 && count("close") == 3);
    session.stop();
    mic::stop();
    mic::stop();
    assert(system((std::string("rm -rf ") + dir).c_str()) == 0);
    printf("test_aa_mic OK\n");
    return 0;
}

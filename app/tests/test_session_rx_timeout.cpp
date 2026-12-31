// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for the dead-phone timeout in aa_session: the session ends when the phone has sent nothing for NBT_RX_TIMEOUT_S,
// however often other threads wake it, and stays up while the phone sends anything at all. A program of its own because
// rxTimeoutMs() caches its value and test_session_sensors runs with the timeout off. All values are made up.
#include "stub_cryptor.hpp"
#define NBT_HANDSHAKE_S 3
#include "aa_session.cpp"
#include <assert.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace nbt;

enum { kLimitMs = 2000, kLateMs = 1500 };   // the limit set in main, and how late past it the session may end

static uint32_t testNowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

// Reads and drops whatever the session has sent, for up to ms.
static void discardFor(int fd, int ms) {
    const uint32_t start = testNowMs();
    uint8_t junk[512];
    for (;;) {
        const int left = ms - (int)(testNowMs() - start);
        if (left <= 0) return;
        struct pollfd pf;
        pf.fd = fd;
        pf.events = POLLIN;
        pf.revents = 0;
        if (poll(&pf, 1, left) <= 0) return;
        if (read(fd, junk, sizeof(junk)) <= 0) return;
    }
}

// A plain SensorStartRequest on channel 1, as a bulk frame with the encryption flag off.
static const uint8_t kStartNight[] = { 0x01, 0x03, 0x00, 0x04, 0x80, 0x01, 0x08, 0x0A };

static void writeAll(int fd, const uint8_t* p, size_t n) {
    assert(write(fd, p, n) == (ssize_t)n);
}

static AASession* newSession(int sv[2]) {
    AASession* s = new AASession();
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    assert(s->start(sv[0]));
    return s;
}

static void endSession(AASession* s, int sv[2]) {
    s->stop();
    close(sv[1]);
    delete s;
}

// How long the session lasted from now, reading what it sends and posting day or night every postEveryMs (0: none). Gives up at
// maxMs, returning maxMs.
static uint32_t lifetime(AASession* s, int fd, int postEveryMs, uint32_t maxMs) {
    const uint32_t start = testNowMs();
    while (s->isActive() && testNowMs() - start < maxMs) {
        if (postEveryMs) s->postNightMode(testNowMs() / 300 % 2 != 0);
        discardFor(fd, postEveryMs ? postEveryMs : 50);
    }
    return s->isActive() ? maxMs : testNowMs() - start;
}

// A silent phone from the moment the session starts.
static void testSilentPhone() {
    int sv[2];
    AASession* s = newSession(sv);
    const uint32_t took = lifetime(s, sv[1], 0, kLimitMs + 4000);
    printf("silent phone: ended after %u ms\n", took);
    assert(took >= kLimitMs - 100 && took <= kLimitMs + kLateMs);
    endSession(s, sv);
}

// The same with the car posting: each post wakes the session, and that must not count as hearing from the phone.
static void testSilentPhoneCarPosting() {
    int sv[2];
    AASession* s = newSession(sv);
    writeAll(sv[1], kStartNight, sizeof(kStartNight));
    discardFor(sv[1], 100);
    const uint32_t took = lifetime(s, sv[1], 300, kLimitMs + 4000);
    printf("silent phone, car posting: ended after %u ms\n", took);
    assert(took <= kLimitMs + kLateMs);
    endSession(s, sv);
}

// Half a header and then nothing: part of a frame is the last the phone said.
static void testSilentAfterHalfAHeader() {
    int sv[2];
    AASession* s = newSession(sv);
    writeAll(sv[1], kStartNight, 2);
    const uint32_t took = lifetime(s, sv[1], 0, kLimitMs + 4000);
    printf("half a header: ended after %u ms\n", took);
    assert(took <= kLimitMs + kLateMs);
    endSession(s, sv);
}

// A phone that keeps talking stays connected well past the limit, with the car posting.
static void testTalkingPhoneStays() {
    int sv[2];
    AASession* s = newSession(sv);
    writeAll(sv[1], kStartNight, sizeof(kStartNight));
    const uint32_t start = testNowMs();
    while (testNowMs() - start < kLimitMs * 3u) {
        s->postNightMode(testNowMs() / 300 % 2 != 0);
        writeAll(sv[1], kStartNight, sizeof(kStartNight));  // answered, and otherwise harmless
        discardFor(sv[1], 500);
        assert(s->isActive());
    }
    endSession(s, sv);
}

// One byte at a time still counts: the frame takes longer than the limit, and each byte shows the phone is there.
static void testSlowBytesStay() {
    int sv[2];
    AASession* s = newSession(sv);
    for (size_t i = 0; i < sizeof(kStartNight); ++i) {
        writeAll(sv[1], kStartNight + i, 1);
        discardFor(sv[1], 500);
        assert(s->isActive());
    }
    assert(sizeof(kStartNight) * 500u > (unsigned)kLimitMs);
    endSession(s, sv);
}

// By cable the limit is 15 s (1.7), and NBT_RX_TIMEOUT_S is not set: a phone that is silent for 7 s stays.
static void testCable() {
    unsetenv("NBT_RX_TIMEOUT_S");
    int sv[2];
    AASession* s = new AASession();
    s->setCable(true);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    assert(s->start(sv[0]));
    const uint32_t took = lifetime(s, sv[1], 0, 20000);
    printf("silent phone by cable: ended after %u ms\n", took);
    assert(took >= 14900 && took <= 15000 + kLateMs);
    endSession(s, sv);
}

// A phone that goes on asking but takes no answer: the car's side fills up. Its own silence would not end that, as it is not silent.
static void testTakesNothing() {
    int sv[2];
    AASession* s = new AASession();
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    const int small = 4096;
    setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &small, sizeof(small));
    assert(s->start(sv[0]));
    const uint32_t start = testNowMs();
    while (s->isActive() && testNowMs() - start < 12000) {
        if (send(sv[1], kStartNight, sizeof(kStartNight), MSG_DONTWAIT) < 0) usleep(20000);
        else usleep(200);
    }
    const uint32_t took = testNowMs() - start;
    printf("takes nothing: ended after %u ms\n", took);
    assert(!s->isActive() && took >= kLimitMs - 100);
    endSession(s, sv);
}

// Keeps the connection busy without ever getting through TLS.
static void testNoHandshake() {
    AACryptor::done() = false;
    int sv[2];
    AASession* s = newSession(sv);
    const uint32_t start = testNowMs();
    while (s->isActive() && testNowMs() - start < 12000) {
        if (write(sv[1], kStartNight, sizeof(kStartNight)) < 0) break;
        discardFor(sv[1], 200);
    }
    const uint32_t took = testNowMs() - start;
    printf("no TLS: ended after %u ms\n", took);
    assert(!s->isActive() && took >= 2500 && took < 7000);
    endSession(s, sv);
    AACryptor::done() = true;
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    setenv("NBT_RX_TIMEOUT_S", "2", 1);
    testSilentPhone();
    testSilentPhoneCarPosting();
    testSilentAfterHalfAHeader();
    testTalkingPhoneStays();
    testSlowBytesStay();
    testTakesNothing();
    testNoHandshake();
    testCable();
    printf("test_session_rx_timeout OK\n");
    return 0;
}

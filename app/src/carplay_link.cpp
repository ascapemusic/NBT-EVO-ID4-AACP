// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "carplay_link.hpp"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0   // QNX: SIGPIPE is ignored (main)
#endif

namespace nbt {

static bool readAll(int fd, uint8_t* b, size_t n) {
    while (n) {
        const ssize_t r = recv(fd, b, n, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        b += r;
        n -= (size_t)r;
    }
    return true;
}

CarplayLink::CarplayLink() : sound_(NULL), soundUser_(NULL), listen_(-1), fd_(-1), shown_(-1), level_(-1), min_(-1), wanted_(false), granted_(false), told_(false) {
    memset(&cb_, 0, sizeof(cb_));
    pthread_mutex_init(&out_mutex_, NULL);
    pthread_mutex_init(&session_mutex_, NULL);
}

bool CarplayLink::start(uint16_t port, const Callbacks& cb) {
    cb_ = cb;
    const int one = 1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   // never reachable from the hotspot
    listen_ = socket(AF_INET, SOCK_STREAM, 0);
    pthread_t t;
    if (listen_ < 0 || setsockopt(listen_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) != 0 ||
        bind(listen_, (struct sockaddr*)&a, sizeof(a)) != 0 || listen(listen_, 1) != 0 ||
        pthread_create(&t, NULL, &threadStub, this) != 0) {
        printf("[CarPlay] 127.0.0.1:%u: %s: no CarPlay this run\n", port, strerror(errno));
        if (listen_ >= 0) close(listen_);
        listen_ = -1;
        return false;
    }
    pthread_detach(t);
    printf("[CarPlay] waiting for nbt-carplay on 127.0.0.1:%u\n", port);
    return true;
}

void* CarplayLink::threadStub(void* self) {
    static_cast<CarplayLink*>(self)->loop();
    return NULL;
}

void CarplayLink::loop() {
    for (;;) {
        const int fd = accept(listen_, NULL, NULL);
        if (fd < 0) { usleep(200000); continue; }
        const int one = 1, buf = 512 * 1024;
        struct timeval tv = { 2, 0 };   // a key must not wait longer for a nbt-carplay that hangs
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
        setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &buf, sizeof(buf));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        pthread_mutex_lock(&out_mutex_);
        fd_ = fd;
        shown_ = -1;
        const int lv = level_, mn = min_;
        pthread_mutex_unlock(&out_mutex_);
        printf("[CarPlay] nbt-carplay is there\n");
        if (lv >= 0) level(lv, mn);
        serve(fd);
        pthread_mutex_lock(&session_mutex_);
        end();
        pthread_mutex_unlock(&session_mutex_);
        pthread_mutex_lock(&out_mutex_);
        fd_ = -1;
        pthread_mutex_unlock(&out_mutex_);
        close(fd);
        printf("[CarPlay] nbt-carplay went away\n");
    }
}

void CarplayLink::serve(int fd) {
    std::vector<uint8_t> data;
    uint8_t h[8];
    while (readAll(fd, h, sizeof(h))) {
        const size_t n = ((size_t)h[4] << 24) | ((size_t)h[5] << 16) | ((size_t)h[6] << 8) | h[7];
        if (n > 8u * 1024 * 1024) { printf("[CarPlay] a message of %u bytes: connection closed\n", (unsigned)n); return; }
        if (data.size() < n) data.resize(n);   // postVideoFrame swaps the buffer with an older one
        if (n && !readAll(fd, &data[0], n)) return;
        if (h[0] == 'C' || h[0] == 'E') {
            pthread_mutex_lock(&session_mutex_);
            end();                             // C without E: a new iPhone session took over
            if (h[0] == 'C') { wanted_ = true; told_ = false; begin(); }
            pthread_mutex_unlock(&session_mutex_);
            continue;
        }
        pthread_mutex_lock(&session_mutex_);   // held over the callbacks: after giveWay() nothing of CarPlay comes any more
        const bool on = granted_;
        if (h[0] == 'A') {
            const bool wanted = n > 0 && data[0] == 1;
            if (sound_ && (on || !wanted)) sound_(wanted, soundUser_);
            else if (wanted) soundAnswer(sound_ ? 1 : 3);   // Android Auto runs: asked again later. No way at all: refused
        } else if (!on || (n == 0 && h[0] != 'X')) {
        } else if (h[0] == 'P') cb_.config(&data[0], n, cb_.user);
        else if (h[0] == 'V') cb_.picture(data, n, cb_.user);
        else if (h[0] == 'X') cb_.leave(cb_.user);
        pthread_mutex_unlock(&session_mutex_);
    }
}

void CarplayLink::begin() {
    if (!wanted_ || granted_) return;
    granted_ = cb_.up(cb_.user);
    if (granted_) { send('F', NULL, 0); return; }
    if (!told_) { told_ = true; send('N', NULL, 0); }
}

void CarplayLink::end() {
    if (sound_) sound_(false, soundUser_);
    if (granted_) cb_.down(cb_.user);
    wanted_ = granted_ = false;
}

void CarplayLink::service() {
    if (pthread_mutex_trylock(&session_mutex_) != 0) return;   // it is starting or ending right now
    if (wanted_ && !granted_) begin();
    pthread_mutex_unlock(&session_mutex_);
}

void CarplayLink::giveWay() {
    pthread_mutex_lock(&session_mutex_);
    if (granted_) {
        send('D', NULL, 0);
        end();
    }
    pthread_mutex_unlock(&session_mutex_);
}

void CarplayLink::send(char type, const void* data, size_t n) {
    uint8_t m[264] = { (uint8_t)type, 0, 0, 0, 0, 0, 0, (uint8_t)n };
    if (n > 250) return;
    if (n) memcpy(m + 8, data, n);
    pthread_mutex_lock(&out_mutex_);
    if (fd_ >= 0 && ::send(fd_, m, 8 + n, MSG_NOSIGNAL) != (ssize_t)(8 + n)) shutdown(fd_, SHUT_RDWR);   // loop() closes it
    pthread_mutex_unlock(&out_mutex_);
}

void CarplayLink::shown(bool carplay) {
    pthread_mutex_lock(&out_mutex_);
    const bool tell = fd_ >= 0 && shown_ != (carplay ? 1 : 0);
    if (tell) shown_ = carplay ? 1 : 0;
    pthread_mutex_unlock(&out_mutex_);
    const uint8_t v = carplay ? 1 : 0;
    if (tell) send('S', &v, 1);
}

void CarplayLink::soundAnswer(int answer) {
    const uint8_t v = (uint8_t)answer;
    send('A', &v, 1);
}

void CarplayLink::level(int level, int min) {
    const uint8_t v[2] = { (uint8_t)level, (uint8_t)min };
    pthread_mutex_lock(&out_mutex_);
    level_ = level;
    min_ = min;
    pthread_mutex_unlock(&out_mutex_);
    send('L', v, 2);
}

void CarplayLink::key(uint32_t code, bool down) {
    char b[48];
    send('K', b, (size_t)snprintf(b, sizeof(b), "K %u %d", (unsigned)code, down ? 1 : 0));
}

void CarplayLink::turn(uint32_t code, int steps) {
    char b[48];
    send('K', b, (size_t)snprintf(b, sizeof(b), "R %u %d", (unsigned)code, steps));
}

// The iPhone streams on while iDrive has the screen; on the way back the new decoder needs a key frame to start from.
void CarplayLink::focus(bool projected) {
    if (projected) send('F', NULL, 0);
}

} // namespace nbt

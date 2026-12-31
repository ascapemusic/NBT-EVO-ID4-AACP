// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the server counts a phone as there from the moment it answers it. main.cpp's startSession may refuse it (the cable is
// chosen, or a session is on): then it says so, and the next phone gets in; without that every later one was refused.
#undef NDEBUG
#include "tcp_server.hpp"
#include <arpa/inet.h>
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static volatile int g_asked;
static void asked(int fd, void* server) {   // as startSession refuses
    ++g_asked;
    close(fd);
    static_cast<nbt::TcpServer*>(server)->notifySessionEnded();
}
static void phone(int port) {
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    struct timeval tv = {3, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    assert(connect(s, (struct sockaddr*)&a, sizeof a) == 0);
    char c;
    assert(recv(s, &c, 1, 0) <= 0);
    close(s);
}
// what main.cpp does, read from it: both ways out of startSession without a session tell the server
static void mainTells() {
    FILE* f = fopen("src/main.cpp", "r");
    assert(f);
    std::string all;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) all.append(b, n);
    fclose(f);
    const size_t from = all.find("static void startSession("), to = all.find("\n}\n", from);
    assert(from != std::string::npos && to != std::string::npos);
    const std::string body = all.substr(from, to - from);
    int refused = 0;
    for (size_t at = 0; (at = body.find("close(client_fd);", at)) != std::string::npos; ++at) {
        const size_t out = body.find("return;", at);
        assert(out != std::string::npos && body.substr(at, out - at).find("notifySessionEnded()") != std::string::npos);
        ++refused;
    }
    assert(refused >= 2);
}
int main() {
    signal(SIGPIPE, SIG_IGN);
    mainTells();
    setenv("NBT_AA_STICK", "1", 1); setenv("NBT_WIRELESS", "1", 1);   // over a USB Wi-Fi adapter a phone comes from this address; no search for phones on this PC's network
    const int port = 20000 + getpid() % 20000;
    nbt::TcpServer s(port);
    s.setConnectionCallback(&asked, &s);
    setvbuf(stdout, NULL, _IONBF, 0);
    assert(s.start());
    for (int i = 1; i <= 3; ++i) {
        phone(port);
        for (int k = 0; k < 40 && g_asked < i; ++k) usleep(50000);
        assert(g_asked == i);
    }
    printf("test_tcp_server OK\n");
    fflush(stdout);
    _exit(0);
}

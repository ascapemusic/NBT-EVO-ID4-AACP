// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test helper, like carplay_link_host.cpp but with everything of nbt-aad that CarPlay goes through: main.cpp's own
// CarPlay part (carplay_main_part.inc, cut out of main.cpp by test_carplay_host.sh), the real AASession, VideoManager and
// DcePlayer, with test_own_video.cpp's stand-ins for the decoder, libscreen and LayerManager. Prints what the decoder got.
#define NBT_OWN_VIDEO_LIB
#include "test_own_video.cpp"
#include "aa_back_home.hpp"
#include "carplay_link.hpp"
#include "carplay_sound.hpp"
#include "cluster/screen_nav.hpp"
#include "session_owner.hpp"
#include <fcntl.h>
#include <signal.h>
#include <time.h>

static double upSec() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static nbt::AASession g_session;
static nbt::AaBackHome g_backHome;
static nbt::SessionOwner g_owner;
static nbt::VideoManager* g_video;
static pthread_mutex_t g_connectMutex = PTHREAD_MUTEX_INITIALIZER;
static volatile bool g_sessionActive;
static volatile sig_atomic_t g_mainWake, g_hideReq;
static double g_sessionStartS;
#include "carplay_main_part.inc"

static void hex(const char* what, const std::string& d) {
    std::string o;
    char b[3];
    for (size_t i = 0; i < d.size(); ++i) { snprintf(b, sizeof(b), "%02x", (uint8_t)d[i]); o += b; }
    printf("%s %s\n", what, o.c_str());
}
// What the decoder was given: the parameters (with a keyframe) and the picture.
static void onPicture(const std::string& d) {
    size_t at = 0;
    if (d.size() > 4 && (d[4] & 0x1f) == 7) { at = d.find(std::string("\0\0\0\1\x65", 5)); hex("config", d.substr(0, at)); }
    hex("picture", d.substr(at));
}
int main(int, char** argv) {
    for (int i = 0; i < 6; ++i) g_pixels[i] = (uint8_t*)malloc(4096 * 1224);
    setvbuf(stdout, NULL, _IOLBF, 0);
    nbt::VideoManager v;
    assert(v.init(1280, 480));
    // an Android Auto phone was there before: its decoder is still open
    assert(v.prepareForSession() && g_windows == 1);
    g_video = &v;
    g_rows = 480;                          // what the next decoder has to be made for
    g_onPicture = &onPicture;
    const nbt::CarplayLink::Callbacks cb = { &onCarplayUp, &onCarplayDown, &onCarplayConfig, &onCarplayPicture, &onCarplayLeave, NULL };
    if (!g_carplay.start((uint16_t)atoi(argv[1]), cb)) return 1;
    fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK);
    bool was = false;
    std::string in;
    for (;;) {
        char b[200];
        const ssize_t n = read(0, b, sizeof(b));
        if (n == 0) return 0;
        if (n > 0) in.append(b, n);
        for (size_t e; (e = in.find('\n')) != std::string::npos; in.erase(0, e + 1)) {
            const std::string l = in.substr(0, e);
            int a = 0, c = 0;
            if (sscanf(l.c_str(), "key %d %d", &a, &c) == 2) g_session.postKeyEvent(a, c != 0);
            else if (sscanf(l.c_str(), "turn %d", &a) == 1) g_session.postRelativeEvent(65536, a);
            else if (l == "giveway") {              // startSession() for an Android phone
                endCarplay();
                assert(g_owner.get() == nbt::kTransportNone && !g_sessionActive && !g_session.isActive());
                g_owner.set(nbt::kTransportTcp);
                printf("taken over\n");
            }
            else if (l == "focus") g_session.postVideoFocus(true);
            else if (sscanf(l.c_str(), "busy %d", &a) == 1) g_owner.set(a ? nbt::kTransportTcp : nbt::kTransportNone);
        }
        g_carplay.service();                       // what main's loop does with it
        const bool act = g_session.isActive();
        if (act != was) {
            was = act;
            if (act) {
                assert(g_owner.get() == nbt::kTransportCarplay && g_sessionActive && g_codecs == 1);
                assert(!nbt::mayStart(g_owner.get(), nbt::kTransportTcp));
                printf("up 1\n");
            } else {
                assert(!g_sessionActive);
                printf("down\n");
            }
        }
        v.setVisible(act);
        v.service();
        g_carplay.shown(act);
        if (g_hideReq) { g_hideReq = 0; printf("leave\n"); }
        usleep(5000);
    }
}

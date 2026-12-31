// SPDX-License-Identifier: GPL-3.0-only
// Host test of src/cluster/screen_nav.cpp: a drawn Waze card and speed limit sign in a picture like CarPlay's, what the
// cluster's two files say after it, and when nothing may be read.
#undef NDEBUG
#include "cluster/screen_nav.cpp"
#include <assert.h>
#include <string>
#include <vector>
#include <sys/time.h>

enum { W = 1280, H = 480 };
static uint8_t g_y[W * H], g_u[W * H / 4], g_v[W * H / 4];
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static bool g_there = true;
static int g_gets;
static bool get(uint8_t* y, uint8_t* uv, int w, int h, void*) {
    pthread_mutex_lock(&g_m);
    assert(w == W && h == H);
    ++g_gets;
    const bool there = g_there;
    if (there) {
        memcpy(y, g_y, sizeof g_y);
        for (size_t i = 0; i < sizeof g_u; ++i) { uv[2 * i] = g_u[i]; uv[2 * i + 1] = g_v[i]; }
    }
    pthread_mutex_unlock(&g_m);
    return there;
}
static void dot(int x, int y, int l, int u = 128, int v = 128) {
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    g_y[y * W + x] = (uint8_t)l; g_u[y / 2 * W / 2 + x / 2] = (uint8_t)u; g_v[y / 2 * W / 2 + x / 2] = (uint8_t)v;
}
static void box(int x0, int y0, int x1, int y1, int l) { for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) dot(x, y, l); }
// a digit of the first font, 8 x 12 cells of s pixels, smoothed between the cells
static void digit(int d, int x, int y, float s, int paper, int ink) {
    for (int j = 0; j < (int)(12 * s); ++j)
        for (int i = 0; i < (int)(8 * s); ++i) {
            const float fx = (i + .5f) / s - .5f, fy = (j + .5f) / s - .5f;
            const int a = fx < 0 ? 0 : (int)fx, b = fy < 0 ? 0 : (int)fy, a1 = a < 7 ? a + 1 : 7, b1 = b < 11 ? b + 1 : 11;
            const float p = fx < 0 ? 0 : fx - a, q = fy < 0 ? 0 : fy - b;
            const signed char* t = sn_digit[d];
            const float v = (t[b * 8 + a] * (1 - p) + t[b * 8 + a1] * p) * (1 - q) + (t[b1 * 8 + a] * (1 - p) + t[b1 * 8 + a1] * p) * q;
            if (v > 0) dot(x + i, y + j, ink); else dot(x + i, y + j, paper);
        }
}
// a line of capitals in the first font of the names' table, 24 pixels high; blur: every letter a mix of two
static void letters(const char* s, int x, int base, bool blur) {
    for (; *s; ++s) {
        if (*s == ' ') { x += 14; continue; }
        const snn_letter *l = 0, *o = 0;
        for (size_t i = 0; i < sizeof snn_letters / sizeof snn_letters[0]; ++i) {
            if (!l && snn_letters[i].c == (unsigned char)*s) l = &snn_letters[i];
            if (!o && snn_letters[i].c == (*s == 'O' ? 'W' : 'O')) o = &snn_letters[i];
        }
        assert(l && o);
        const int w = l->w * 24 / 1000, h = l->h * 24 / 1000;
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i) {
                float fx = (i + .5f) * SNN_GW / w - .5f, fy = (j + .5f) * SNN_GH / h - .5f;
                if (fx < 0) fx = 0;
                if (fy < 0) fy = 0;
                const int a = (int)fx, b = (int)fy, a1 = a < SNN_GW - 1 ? a + 1 : a, b1 = b < SNN_GH - 1 ? b + 1 : b;
                const float p = fx - a, q = fy - b;
                float v = 0;
                for (int k = 0; k < (blur ? 2 : 1); ++k) {
                    const unsigned char* t = (k ? o : l)->g;
                    v += (t[b * SNN_GW + a] * (1 - p) + t[b * SNN_GW + a1] * p) * (1 - q) + (t[b1 * SNN_GW + a] * (1 - p) + t[b1 * SNN_GW + a1] * p) * q;
                }
                dot(x + i, base - h + j, 24 + (int)(v / (blur ? 2 : 1) * (235 - 24) / 255));
            }
        x += w + 4;
    }
}
static const char* g_street = "";
static int g_ring;                                                  // the turn is a roundabout with this exit number (100: not to be read; 200: none, but the way out to the right)
static bool g_blur, g_dockRight, g_mini;
static void toLeft(uint8_t* p, int w, int h, int by) {              // the dock from the left edge to the right one
    std::vector<uint8_t> t(w);
    for (int y = 0; y < h; ++y, p += w) { memcpy(&t[0], p + by, w - by); memcpy(&t[w - by], p, by); memcpy(p, &t[0], w); }
}
static void narrower(uint8_t* p, int w, int h, int by, int black) {  // "MINI screen": both halves moved in, black outside
    for (int y = 0; y < h; ++y, p += w) {
        memmove(p + by, p, w / 2 - by); memmove(p + w / 2, p + w / 2 + by, w / 2 - by);
        memset(p, black, by); memset(p + w - by, black, by);
    }
}
static void scene(bool card, const char* metres, bool left, int limit) {
    pthread_mutex_lock(&g_m);
    memset(g_u, 128, sizeof g_u); memset(g_v, 128, sizeof g_v);
    box(0, 0, W, H, 200);                                              // the map
    box(0, 0, 90, H, 20);                                              // CarPlay's dock
    if (card) {
        box(110, 20, 560, 270, 24);                                    // Waze's card
        const int x = 150, y = 60;                                     // the arrow: up, then to one side
        if (g_ring == 200) {                                           // the ring dim, the way from below round to the right white
            for (int j = -26; j <= 26; ++j)
                for (int i = -26; i <= 26; ++i) {
                    const int r = i * i + j * j;
                    if (r <= 26 * 26 && r >= 18 * 18) dot(x + 36 + i, y + 36 + j, i >= -3 && j >= -3 ? 235 : 56);
                }
            box(x + 32, y + 58, x + 40, y + 76, 235); box(x + 58, y + 32, x + 72, y + 40, 235);
            for (int i = 0; i < 12; ++i) for (int j = -i; j <= i; ++j) dot(x + 84 - i, y + 36 + j, 235);
        } else if (g_ring) {                                           // a thick ring from white to dim grey, the number in it
            for (int j = -36; j <= 36; ++j)
                for (int i = -36; i <= 36; ++i) {
                    const int r = i * i + j * j;
                    if (r <= 36 * 36 && r >= 27 * 27) dot(x + 36 + i, y + 36 + j, 60 + (j + 36) * 175 / 72);
                }
            if (g_ring == 100) { box(x + 28, y + 24, x + 44, y + 48, 235); box(x + 33, y + 30, x + 39, y + 42, 24); }
            else if (g_ring > 9) { digit(g_ring / 10, x + 18, y + 25, 1.8f, 24, 235); digit(g_ring % 10, x + 37, y + 25, 1.8f, 24, 235); }
            else digit(g_ring, x + 26, y + 22, 2.3f, 24, 235);
        } else box(x + 30, y + 24, x + 40, y + 70, 235);
        if (g_ring) ; else if (left) box(x + 8, y + 18, x + 40, y + 28, 235); else box(x + 30, y + 18, x + 62, y + 28, 235);
        for (int i = 0; !g_ring && i < 16; ++i)
            for (int j = -i; j <= i; ++j) dot(left ? x - 6 + i : x + 76 - i, y + 23 + j, 235);
        int dx = 260;
        for (const char* p = metres; *p; ++p, dx += 27) digit(*p - '0', dx, 82, 2.7f, 24, 235);   // 32 high, as on a real card
        dx += 12;                                                      // "m"
        letters(g_street, 260, 160, g_blur);
        box(dx, 90, dx + 6, 116, 235); box(dx + 14, 90, dx + 20, 116, 235); box(dx + 28, 90, dx + 34, 116, 235); box(dx, 90, dx + 34, 95, 235);
    }
    if (limit) {
        const int cx = 1180, cy = 400;
        for (int ring = 0; ring < 2; ++ring)                           // the disc, then the ring: its colour wins at the rim
            for (int y = -45; y <= 45; ++y)
                for (int x = -45; x <= 45; ++x) {
                    const int r = x * x + y * y;
                    if (!ring && r <= 37 * 37) dot(cx + x, cy + y, 235);
                    if (ring && r > 37 * 37 && r <= 44 * 44) dot(cx + x, cy + y, 80, 100, 220);
                }
        digit(limit / 10, cx - 26, cy - 18, 3, 235, 20);
        digit(limit % 10, cx + 2, cy - 18, 3, 235, 20);
    }
    if (g_dockRight) { toLeft(g_y, W, H, 90); toLeft(g_u, W / 2, H / 2, 45); toLeft(g_v, W / 2, H / 2, 45); }
    if (g_mini) { narrower(g_y, W, H, 40, 16); narrower(g_u, W / 2, H / 2, 20, 128); narrower(g_v, W / 2, H / 2, 20, 128); }
    pthread_mutex_unlock(&g_m);
}
static std::string dir, nav, sign;
static std::string text(const std::string& p) {
    char b[1200] = "";
    readText(p.c_str(), b, sizeof b);
    return b;
}
static void put(const std::string& p, const char* s) { FILE* f = fopen(p.c_str(), "w"); assert(f); fputs(s, f); fclose(f); }
static bool has(const std::string& p, const char* s, int ms) {         // within ms
    for (; ms > 0; ms -= 50) { if (text(p).find(s) != std::string::npos) return true; usleep(50000); }
    printf("no \"%s\" in %s:\n%s\n", s, p.c_str(), text(p).c_str());
    return false;
}
static int gets() { pthread_mutex_lock(&g_m); const int n = g_gets; pthread_mutex_unlock(&g_m); return n; }

int main() {
    char t[] = "/tmp/test_screen_nav.XXXXXX";
    dir = mkdtemp(t); nav = dir + "/nav"; sign = dir + "/nbt-aad-speedlimit";
    setenv("NBT_NAV_STATE", nav.c_str(), 1);
    setenv("NBT_CLUSTER_RAM", dir.c_str(), 1);
    setenv("NBT_CLUSTER_DIR", dir.c_str(), 1);
    nbt::ScreenNav s;

    const char* const caps[][2] = { { "W1NDS0R", "WINDSOR" }, { "FRANZ L1SZT", "FRANZ LISZT" }, { "ECH0 PARK", "" }, { "BAB10", "" }, { "A10", "A10" },
                                    { "E65", "E65" }, { "101 LANE", "101 LANE" }, { "Ilica", "Ilica" }, { "", "" } };
    for (size_t i = 0; i < sizeof caps / sizeof caps[0]; ++i) {
        char n[40];
        snprintf(n, sizeof n, "%s", caps[i][0]); capitals(n);
        assert(!strcmp(n, caps[i][1]));
    }

    // the menu's Cluster row is off: no picture is taken at all
    scene(true, "300", false, 50);
    s.start(&get, 0, W, H); usleep(1500000);
    assert(!gets() && text(nav).empty());
    s.stop();

    put(dir + "/cluster.type", "auto\n");
    s.start(&get, 0, W, H);
    assert(has(nav, "\nstatus=1\n", 4000) && has(nav, "\ndist_m=300\n", 100) && has(nav, "\ndist_text=300\nunit=1\n", 100) &&
           has(nav, "\nsrc=screen\n", 100));
    const std::string right = text(nav).substr(text(nav).find("\ntype="), 8);
    assert(has(sign, "limit=50\n", 4000));
    assert(has(nav, "\nroad=\n", 100));
    g_street = "LONGWY"; scene(true, "295", false, 50);                // the street's name; one that is not clear is left out
    assert(has(nav, "\nroad=LONGWY\n", 8000));
    g_blur = true; scene(true, "293", false, 50);
    assert(has(nav, "\nroad=\n", 8000) && text(nav).find("\nstatus=1\n") != std::string::npos);
    g_blur = false; scene(true, "292", false, 50);
    assert(has(nav, "\nroad=LONGWY\n", 14000));
    put(dir + "/waze-names.off", "off\n"); usleep(1200000); scene(true, "294", false, 50);   // the menu's row: the arrow stays, the name goes
    assert(has(nav, "\nroad=\n", 8000) && text(nav).find("\nstatus=1\n") != std::string::npos);
    unlink((dir + "/waze-names.off").c_str()); usleep(1200000); scene(true, "292", false, 50);
    assert(has(nav, "\nroad=LONGWY\n", 14000));
    g_street = "";
    scene(true, "290", false, 70);                                     // counted down, a new limit
    assert(has(nav, "\ndist_m=290\n", 4000) && has(sign, "limit=70\n", 4000));
    scene(true, "80", true, 70);                                       // the next turn, to the other side
    assert(has(nav, "\ndist_m=80\n", 4000));
    assert(text(nav).find(right) == std::string::npos);
    const int rings[] = { 1, 2, 3, 4, 5, 6, 7, 12, 100 };              // roundabouts: the number and no direction (discussion 46); not clear: no arrow
    for (size_t i = 0; i < sizeof rings / sizeof rings[0]; ++i) {
        g_ring = rings[i]; scene(true, "80", false, 70);
        char want[80]; snprintf(want, sizeof want, "\nexit=%d\n", g_ring == 100 ? 0 : g_ring);
        if (!has(nav, g_ring == 100 ? "\ntype=-1\n" : want, 5000)) { printf("ring %d:\n%s\n", g_ring, text(nav).c_str()); return 1; }
        assert(has(nav, want, 100) && has(nav, "\nhas_angle=0\n", 100) && has(nav, "\ndist_m=80\n", 100) && (g_ring == 100 || has(nav, "\ntype=34\n", 100)));
    }
    g_ring = 200; scene(true, "80", false, 70);                        // no number, a direction: the arrow stays
    if (!has(nav, "\nhas_angle=1\n", 5000) || abs(atoi(strstr(text(nav).c_str(), "\nangle=") + 7) - 90) > 20) { printf("ring:\n%s\n", text(nav).c_str()); return 1; }
    assert(has(nav, "\nexit=0\n", 100) && has(nav, "\ntype=34\n", 100));
    g_ring = 0;
    scene(false, "", false, 0);                                        // the route is over
    assert(has(nav, "\nstatus=0\n", 7000));
    for (int i = 0; i < 240 && !access(sign.c_str(), F_OK); ++i) usleep(50000);
    assert(access(sign.c_str(), F_OK));

    // CarPlay leaves the screen: no pictures, the arrow goes
    scene(true, "500", false, 50);
    assert(has(nav, "\ndist_m=500\n", 5000));
    pthread_mutex_lock(&g_m); g_there = false; pthread_mutex_unlock(&g_m);
    assert(has(nav, "\nstatus=0\n", 7000));
    pthread_mutex_lock(&g_m); g_there = true; pthread_mutex_unlock(&g_m);
    assert(has(nav, "\ndist_m=500\n", 5000));

    // Apple Maps guides: in nbt-carplay's file. Our card goes, nothing is read, that file is left alone
    const std::string cp = dir + "/nbt-carplay-nav.state";
    setenv("NBT_CP_NAV_STATE", cp.c_str(), 1);
    put(cp, "seq=9\nstatus=1\ntype=3\nangle=0\nhas_angle=0\ndist_m=700\ndist_text=700\nunit=1\n");
    assert(has(nav, "\nstatus=0\n", 4000));
    { const int before = gets(); usleep(1500000); assert(gets() == before && text(cp).find("\ndist_m=700\n") != std::string::npos); }
    unlink(cp.c_str());
    assert(has(nav, "\ndist_m=500\n", 5000));
    unsetenv("NBT_CP_NAV_STATE");
    // the same with one file for both, as until 1.7.6
    put(nav, "seq=9\nstatus=1\ntype=3\nangle=0\nhas_angle=0\ndist_m=700\ndist_text=700\nunit=1\n");
    usleep(2500000);
    const int n = gets();
    utimes(nav.c_str(), NULL);
    usleep(1500000);
    assert(gets() == n && text(nav).find("\ndist_m=700\n") != std::string::npos && access(sign.c_str(), F_OK));
    s.stop();                                                          // not ours: not cleared
    assert(text(nav).find("\ndist_m=700\n") != std::string::npos);

    // the end of the session clears what is ours; NBT_WAZE=0 keeps it all off
    unlink(nav.c_str());
    s.start(&get, 0, W, H);
    assert(has(nav, "\ndist_m=500\n", 5000));
    s.stop();
    assert(has(nav, "\nstatus=0\n", 100) && access(sign.c_str(), F_OK));
    // right-hand drive: the dock is on the right, the same card and name are read
    unlink(nav.c_str());
    setenv("NBT_DRIVER_SIDE", "right", 1);
    g_dockRight = true; g_street = "LONGWY"; scene(true, "300", false, 50);
    s.start(&get, 0, W, H);
    assert(has(nav, "\nstatus=1\n", 4000) && has(nav, "\ndist_m=300\n", 100) && text(nav).find(right) != std::string::npos);
    assert(has(nav, "\nroad=LONGWY\n", 8000) && has(sign, "limit=50\n", 4000));
    s.stop();
    unsetenv("NBT_DRIVER_SIDE");
    g_dockRight = false;
    // "MINI screen": the picture is 40 px narrower on each side, the dock left or right
    setenv("NBT_MINI", "1", 1);
    for (int i = 0; i < 2; ++i) {
        unlink(nav.c_str()); unlink(sign.c_str());
        if (i) setenv("NBT_DRIVER_SIDE", "right", 1);
        g_mini = true; g_dockRight = i; scene(true, i ? "600" : "400", false, 50);
        s.start(&get, 0, W, H);
        assert(has(nav, i ? "\ndist_m=600\n" : "\ndist_m=400\n", 5000) && text(nav).find(right) != std::string::npos);
        assert(has(nav, "\nroad=LONGWY\n", 8000) && has(sign, "limit=50\n", 4000));
        s.stop();
    }
    unsetenv("NBT_MINI"); unsetenv("NBT_DRIVER_SIDE");
    g_mini = g_dockRight = false; g_street = ""; scene(true, "500", false, 50);
    // Android Auto: only the sign, and only while the phone guides; its file is never written
    unlink(nav.c_str());
    scene(true, "500", false, 50);
    int n2 = gets();
    s.start(&get, 0, W, H, true); usleep(1500000);
    assert(gets() == n2 && access(sign.c_str(), F_OK));
    const char* const guided = "seq=4\nstatus=1\ntype=3\nangle=0\nhas_angle=0\ndist_m=700\ndist_text=700\nunit=1\n";
    put(nav, guided);
    assert(has(sign, "limit=50\n", 5000) && text(nav) == guided);
    put(nav, "seq=5\nstatus=2\ntype=0\n");                             // the route is over
    for (int i = 0; i < 60 && !access(sign.c_str(), F_OK); ++i) usleep(50000);
    assert(access(sign.c_str(), F_OK));
    s.stop();
    assert(text(nav) == "seq=5\nstatus=2\ntype=0\n");
    unlink(nav.c_str());
    setenv("NBT_WAZE", "0", 1);
    const int m = gets();
    s.start(&get, 0, W, H); usleep(1200000); s.stop();
    assert(gets() == m);
    if (system(("rm -rf " + dir).c_str())) {}
    printf("test_screen_nav OK\n");
    return 0;
}

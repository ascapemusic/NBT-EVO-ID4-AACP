// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test for iDrive's keys 1 to 8: car/quick_keys.hpp on most::Client with the fake DsiClient, quick_open.hpp (did a key
// open the menu entry's page?), and that every consumer of nbt-aad's that watches the link still finds room on the client.
#include "car/cameras.hpp"
#include "car/ccs_input.hpp"
#include "car/input_activity.hpp"
#include "car/quick_keys.hpp"
#include "car/volume_input.hpp"
#include "most_fixture.hpp"
#include "most/ids.hpp"
#include "most/msg.hpp"
#include "quick_open.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <vector>
using namespace nbt;
using namespace nbt::car;
using namespace nbt::most;

static std::vector<int> g_seen;   // 3: key 3 down, -3: up
static void onKey(int key, bool down, void* user) { assert(user == &g_seen); g_seen.push_back(down ? key : -key); }
static void send(const char* bytes, size_t n, uint8_t inst = 0x0C, uint16_t fkt = 0xC02, uint8_t op = kOpStatus) {
    Msg m;
    m.txType = 0; m.varTag = 2; m.varVal = 0; m.dst = 0x5001; m.src = 0x2021;
    m.fblock = 0x15; m.inst = inst; m.fkt = fkt; m.opType = op; m.hdrTag = 0;
    m.data.assign(bytes, bytes + n);
    const std::vector<uint8_t> f = buildMessage(m);
    fake_dsi::data(kInfoMessage, &f[0], (uint32_t)f.size());
}
static bool saw(int a, int b = 0) {
    std::vector<int> w;
    if (a) w.push_back(a);
    if (b) w.push_back(b);
    const bool same = g_seen == w;
    g_seen.clear();
    return same;
}

static void testKeys() {
    Client c;
    QuickKeys k;
    assert(k.attach(c, &onKey, &g_seen));
    most_fixture::startClient(c);
    send("\0\0\1\0\0\0\0\0", 8); assert(saw(0));              // touched only
    send("\0\0\2\0\0\0\0\0", 8); assert(saw(3));
    send("\0\0\2\0\0\0\0\0", 8); assert(saw(0));              // each receiver's copy
    send("\0\0\1\0\0\0\0\0", 8); assert(saw(-3));             // up, the finger still on it
    send("\0\0\2\0\0\0\0\0", 8); send("\0\0\0\0\0\0\0\0", 8); assert(saw(3, -3));
    send("\0\0\0\0\0\0\0\2", 8, 0x02); assert(saw(8));        // another instance
    send("\2\0\0\0\0\0\0\0", 8); assert(saw(1, -8));
    send("\0\0\0\0\0\0", 6); assert(saw(-1));                 // six keys
    send("\3\2\0\0\0\0\0\0", 8); send("", 0); send("\2\2\2\2\2\2\2\2\2", 9); assert(saw(0));   // not what we know
    send("\2\0\0\0\0\0\0\0", 8, 0x0C, 0xC03); send("\2\0\0\0\0\0\0\0", 8, 0x0C, 0xC02, kOpGet); assert(saw(0));
    send("\0\2\0\0\0\0\0\0", 8); assert(saw(2));
    fake_dsi::detach();                                       // the link went with the key down: its next press counts
    fake_dsi::attach();
    fake_dsi::detach();
}

static void onCcs(const CcsEvent&, void*) {}
static void onInput(const char*, void*) {}
static void testRoom() {   // main.cpp's order; the cameras come last, and without them the picture would stay over a camera
    Client c;
    CcsInput ccs; InputActivity in; VolumeInput vol; QuickKeys k; Cameras cam;
    const CcsConfig cfg = readCcsConfig();
    assert(ccs.attach(c, cfg, &onCcs, NULL) && in.attach(c, cfg, &onInput, NULL) && vol.attach(c, NULL, NULL));
    assert(k.attach(c, &onKey, &g_seen) && cam.attach(c));
}

static void testOpen() {
    {   QuickOpen q;                                          // the key, then the page; once only
        assert(!q.by(3, 1000, 1100));                         // no page
        q.opened(1200); assert(q.by(3, 1000, 1200) == 3 && !q.by(3, 1000, 1400));
        q.opened(2000); assert(!q.by(3, 1000, 2000));         // the page again, from the same press
        q.opened(2300); assert(!q.by(3, 1150, 2300));         // its release
        q.opened(9000); assert(q.by(3, 8800, 9000) == 3); }
    {   QuickOpen q;                                          // chosen with the controller: the page, whatever comes later
        q.opened(5000); assert(!q.by(0, 4900, 5000) && !q.by(4, 5100, 5200)); }
    {   QuickOpen q;                                          // the key heard a little later than iDrive opened the page
        q.opened(5000); assert(!q.by(0, 900, 5000) && !q.by(0, 900, 5200) && q.by(1, 5150, 5400) == 1); }
    {   QuickOpen q;                                          // an old press, and one long after the page
        q.opened(9000); assert(!q.by(2, 6000, 9000) && !q.by(2, 6000, 9700) && !q.by(2, 9750, 9800)); }
    {   QuickOpen q;                                          // left before it was known
        q.opened(9000); q.left(); assert(!q.by(2, 9100, 9200)); }
    {   QuickOpen q;                                          // the clock's wrap
        q.opened(0x50u); assert(q.by(5, 0xffffff00u, 0x50u) == 5); }
    const char* const f = "/tmp/test_quick_keys.press";
    int key = -1; uint32_t ms = 0;
    unlink(f); assert(!lastPress(f, &key, &ms));
    notePress(f, 7, 4294967295u); assert(lastPress(f, &key, &ms) && key == 7 && ms == 4294967295u);
    notePress(f, 0, 12); assert(lastPress(f, &key, &ms) && key == 0 && ms == 12);
    unlink(f);
}

int main() {
    testKeys();
    testRoom();
    testOpen();
    printf("test_quick_keys OK\n");
    return 0;
}

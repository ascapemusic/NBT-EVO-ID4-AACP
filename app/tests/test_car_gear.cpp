// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for car/gear.hpp: the gear codes, then CarGear on most::Client with the fake DsiClient, from DSI frame to callback.
#include "car/gear.hpp"
#include "most_fixture.hpp"
#include "most/ids.hpp"
#include "most/msg.hpp"
#include "video/dce_rules.hpp"

#include <assert.h>
#include <stdio.h>
#include <vector>

using namespace nbt;
using namespace nbt::car;
using namespace nbt::most;

static std::vector<int> g_seen;
static void onGear(int gear, void* user) { assert(user == &g_seen); g_seen.push_back(gear); }

static void testCodes() {
    assert(gearFromRaw(1) == kGearNeutral && gearFromRaw(2) == kGearReverse && gearFromRaw(3) == kGearPark);
    for (int raw = 4; raw <= 14; ++raw) assert(gearFromRaw(raw) == kGearDriveFirst);
    assert(gearFromRaw(0) == -1 && gearFromRaw(-1) == -1);
    for (int raw = 15; raw <= 255; ++raw) assert(gearFromRaw(raw) == -1);

    // what the menu entry hands over, and the gear to go by
    assert(gearFromText("gear 2  \n") == kGearReverse && gearFromText("gear 3") == kGearPark && gearFromText("gear 10 \n") == kGearDriveFirst);
    assert(gearFromText("gear 0") == -1 && gearFromText("gear") == -1 && gearFromText("") == -1 && gearFromText(NULL) == -1 && gearFromText("pdc 2") == -1);
    assert(gearKnown(-1, kGearReverse) == kGearReverse);              // already in reverse when nbt-aad starts
    assert(gearKnown(kGearPark, kGearReverse) == kGearPark && gearKnown(kGearReverse, kGearPark) == kGearReverse);   // the car's own word first
    assert(gearKnown(-1, -1) == -1);
    // the picture and the camera: started in reverse; the MOST connection lost in reverse and back; out of reverse again
    assert(!nbt::dceGearAllows(true, gearKnown(-1, gearFromText("gear 2")), kGearReverse, true));
    assert(!nbt::dceGearAllows(true, gearKnown(-1, kGearReverse), kGearReverse, false));
    assert(nbt::dceGearAllows(true, gearKnown(kGearDriveFirst, kGearReverse), kGearReverse, true));
    assert(nbt::dceGearAllows(true, gearKnown(-1, kGearPark), kGearReverse, true));
}

static void send(uint16_t fkt, uint8_t op, const uint8_t* p, uint8_t len, uint8_t fblock = kGearFBlock, uint8_t inst = kGearInst) {
    Msg m;
    m.txType = 0; m.varTag = 2; m.varVal = 0; m.dst = 0x5001; m.src = 0x2021;
    m.fblock = fblock; m.inst = inst; m.fkt = fkt; m.opType = op; m.hdrTag = 0;
    m.data.assign(p, p + len);
    const std::vector<uint8_t> f = buildMessage(m);
    fake_dsi::data(kInfoMessage, &f[0], (uint32_t)f.size());
}
static void gear(uint8_t raw) { send(kGearFkt, kOpStatus, &raw, 1); }

static void testClient() {
    Client c;
    CarGear g;
    assert(g.attach(c, &onGear, &g_seen));
    most_fixture::startClient(c);
    assert(g_seen.empty());                             // nothing is made up before the car has reported

    gear(3); gear(2); gear(1); gear(5); gear(11);
    const int want[] = { kGearPark, kGearReverse, kGearNeutral, kGearDriveFirst, kGearDriveFirst };
    assert(g_seen == std::vector<int>(want, want + 5));

    // The same gear again is handed on too: after a lost connection the main loop has forgotten it.
    gear(2); gear(2);
    assert(g_seen.size() == 7 && g_seen[5] == kGearReverse && g_seen[6] == kGearReverse);

    // Says nothing, malformed, or not ours: another op, function block, instance or function.
    const uint8_t two[2] = { 2, 2 };
    gear(0); gear(15); gear(255);
    send(kGearFkt, kOpStatus, two, 2);
    send(kGearFkt, kOpStatus, two, 0);
    send(kGearFkt, kOpGet, two, 1);
    send(kGearFkt, kOpStatus, two, 1, 0x06);
    send(kGearFkt, kOpStatus, two, 1, kGearFBlock, 0x01);
    send(0x210, kOpStatus, two, 1);
    assert(g_seen.size() == 7);
    fake_dsi::detach();
}

int main() {
    testCodes();
    testClient();
    printf("test_car_gear OK\n");
    return 0;
}

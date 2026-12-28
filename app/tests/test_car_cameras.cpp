// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 CarsDone
// Host test: side view cameras and night vision (car/cameras.hpp).
#undef NDEBUG
#include "car/cameras.hpp"
#include "most_fixture.hpp"
using namespace nbt::most;
static void e2(uint16_t fkt, const char* bytes, size_t n, uint8_t op = kOpStatus) {
    Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0; m.dst = 0x2021; m.src = 0x0130; m.fblock = 0xE2; m.inst = 0; m.fkt = fkt; m.opType = op; m.hdrTag = 1;
    m.data.assign(bytes, bytes + n);
    const std::vector<uint8_t> f = buildMessage(m);
    fake_dsi::data(kInfoMessage, &f[0], (uint32_t)f.size());
}
int main() {
    fake_dsi::reset();
    Client c;
    nbt::car::Cameras k;
    volatile sig_atomic_t wake = 0;
    assert(k.attach(c, &wake));
    most_fixture::startClient(c);
    assert(!k.open());
    e2(0x691, "\2\0\0\0\2\0", 6); assert(!k.open() && !wake);
    e2(0x691, "\1\0\0\0\1\0", 6); assert(k.open() == nbt::car::Cameras::kSide && wake);
    e2(0x691, "\2\0\0\0\1\0", 6); assert(k.open());           // the video is still on
    e2(0x691, "\3\0\0\0\3\0", 6); assert(k.open());           // says nothing
    e2(0x663, "\2\0\0\0\0\0\0", 7); assert(k.open() == (nbt::car::Cameras::kSide | nbt::car::Cameras::kNight));
    e2(0x691, "\2\0\0\0\2\0", 6); assert(k.open() == nbt::car::Cameras::kNight);
    e2(0x663, "\1\0\0\0\0\0\0", 7); assert(!k.open());
    e2(0x691, "\1", 1); e2(0x691, "\1\0\0\0\1\0", 6, kOpError); e2(0x663, "", 0); assert(!k.open());
    e2(0x691, "\1\0\0\0\1\0", 6); assert(k.open());
    fake_dsi::detach(); assert(!k.open());                    // its end could go unseen
    printf("test_car_cameras OK\n");
    return 0;
}

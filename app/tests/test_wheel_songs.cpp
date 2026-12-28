// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test of src/car/wheel_songs.hpp with the messages of the car's logs of 2026-12-15.
#undef NDEBUG
#include "car/wheel_songs.hpp"
#include <assert.h>
#include <stdio.h>
using namespace nbt;
int main() {
    const uint32_t next = AAK_MEDIA_NEXT, prev = AAK_MEDIA_PREVIOUS, pp = AAK_MEDIA_PLAY_PAUSE, phone = AAK_HEADSETHOOK;
    {   car::WheelSongs w;                                              // the start of the log: values that say nothing
        assert(!w.feed(0x400, 0, 0) && !w.feed(0xC30, 0xff, 0) && !w.feed(0xC31, 3, 0) && !w.feed(0xC31, 0, 5) && !w.feed(0xC30, 0x7f, 10));
        assert(w.feed(0xC30, 0x80, 1000) == next && !w.feed(0xC30, 0x80, 1001) && !w.feed(0xC30, 0x7f, 1050));
        assert(w.feed(0xC30, 0x7e, 1100) == prev && w.feed(0xC30, 0x80, 1160) == next);      // straight to the other way
        assert(!w.feed(0xC30, 0x7f, 1200) && w.feed(0xC30, 0x80, 1400) == next); }
    {   car::WheelSongs w;                                              // one quick turn: one song
        assert(w.feed(0xC30, 0x80, 100) == next && !w.feed(0xC30, 0x81, 140) && !w.feed(0xC30, 0x80, 180) && !w.feed(0xC30, 0x7f, 200));
        assert(w.feed(0xC30, 0x81, 600) == next && w.feed(0xC30, 0x7d, 900) == prev); }
    {   car::WheelSongs w;                                              // press: on the release, once
        assert(!w.feed(0xC31, 1, 100) && !w.feed(0xC31, 1, 101) && w.feed(0xC31, 0, 200) == pp && !w.feed(0xC31, 0, 201)); }
    {   car::WheelSongs w;                                              // the phone list is iDrive's, each turn keeps it
        assert(w.feed(0x400, 1, 1000) == phone && !w.feed(0x400, 0, 1100));
        assert(!w.feed(0xC30, 0x80, 4000) && !w.feed(0xC30, 0x7f, 4050) && !w.feed(0xC31, 1, 7000) && !w.feed(0xC31, 0, 7100));
        assert(w.feed(0xC30, 0x7e, 8100) == prev && !w.feed(0x511, 2, 9000)); }
    {   car::WheelSongs w;                                              // the phone button: once a press, however often it is told
        assert(w.feed(0x400, 1, 0) == phone && !w.feed(0x400, 1, 3) && !w.feed(0x400, 0, 90) && !w.feed(0x400, 1, 92) && !w.feed(0x400, 0, 95));
        assert(w.feed(0x400, 1, 700) == phone && !w.feed(0x400, 0, 760)); }
    {   car::WheelSongs w;                                              // over the clock's end
        w.feed(0x400, 1, 0xfffffff0u);
        assert(!w.feed(0xC30, 0x80, 0x100) && !w.feed(0xC30, 0x7f, 0x110) && w.feed(0xC30, 0x80, 0x100 + 4000) == next); }
    printf("test_wheel_songs OK\n");
    return 0;
}

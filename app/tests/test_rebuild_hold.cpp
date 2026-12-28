// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// video/rebuild_hold.hpp: pictures that arrive while the iDrive 4 decoder is rebuilt are kept from the first keyframe
// on and handed to the decoder's queue in order; without a keyframe or past the queue size, nothing is kept.
#include "video/rebuild_hold.hpp"

#include <assert.h>
#include <stdio.h>

using namespace nbt;

static VideoQueueItem pic(uint8_t tag, bool idr) {
    VideoQueueItem it;
    it.data.assign(4, tag);
    it.data_length = 4;
    it.is_idr = idr;
    return it;
}

int main() {
    RebuildHold h(5);
    FrameQueue q(15);
    VideoQueueItem it = pic(1, false);
    assert(!h.offer(it));                          // not begun: nothing kept
    h.begin();
    it = pic(1, false);
    assert(!h.offer(it) && h.skipped() == 1);      // before the first keyframe: no use
    it = pic(2, true);
    assert(h.offer(it) && it.data.empty());        // the keyframe: kept, its bytes taken
    for (uint8_t t = 3; t <= 5; ++t) { it = pic(t, false); assert(h.offer(it)); }
    assert(h.size() == 4);
    assert(h.flushInto(q) == 4 && !h.on() && q.size() == 4);
    VideoQueueItem out;
    for (uint8_t t = 2; t <= 5; ++t) { assert(q.pop(out) && out.data[0] == t && out.is_idr == (t == 2)); }
    // more than fits: given up, the old way (wait for a keyframe)
    h.begin();
    for (uint8_t t = 1; t <= 5; ++t) { it = pic(t, t == 1); assert(h.offer(it)); }
    it = pic(6, false);
    assert(!h.offer(it) && h.overflowed() && !h.on() && h.size() == 0);
    assert(h.flushInto(q) == 0);
    // cancelled (decoder failed)
    h.begin();
    it = pic(1, true);
    assert(h.offer(it));
    h.cancel();
    assert(!h.on() && h.size() == 0 && h.flushInto(q) == 0);
    printf("test_rebuild_hold OK\n");
    return 0;
}

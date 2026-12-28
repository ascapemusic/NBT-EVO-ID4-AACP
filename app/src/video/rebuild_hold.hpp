// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// iDrive 4, back to Android Auto after iDrive had the screen (PDC, camera, a hard key): the hardware decoder is built
// again, which takes 0.55-0.65 s (car 2026-12-15). Until now the phone was asked for its picture only after that, and
// its keyframe came ~0.5 s later again (1.15 s in all). With this hold, the phone is asked first; what it sends while
// the decoder is being built is kept here, from its first keyframe on, and goes to the decoder as soon as it exists.
// Without a keyframe, or with more than fits, nothing is kept (the old way: wait for the next keyframe).
// Not thread safe: the caller holds its queue lock. Unit test tests/test_rebuild_hold.cpp.
#ifndef NBT_VIDEO_REBUILD_HOLD_HPP
#define NBT_VIDEO_REBUILD_HOLD_HPP

#include "frame_queue.hpp"

namespace nbt {

class RebuildHold {
public:
    explicit RebuildHold(size_t cap) : held_(cap), on_(false), skipped_(0), overflowed_(false) {}

    void begin() { held_.clear(); on_ = true; skipped_ = 0; overflowed_ = false; }
    bool on() const { return on_; }
    size_t size() const { return held_.size(); }
    unsigned skipped() const { return skipped_; }        // pictures before the first keyframe (no use without one)
    bool overflowed() const { return overflowed_; }

    // A picture while the decoder is being built. True: kept (it takes item's data). False: not kept.
    bool offer(VideoQueueItem& item) {
        if (!on_) return false;
        if (held_.empty() && !item.is_idr) { ++skipped_; return false; }
        if (held_.size() >= held_.capacity()) {   // more than the decoder's queue takes at once: give up, old way
            overflowed_ = true;
            held_.clear();
            on_ = false;
            return false;
        }
        held_.push(item);
        return true;
    }

    // The decoder exists: everything kept goes to its queue, in order. Returns how many (0: the caller waits for a
    // keyframe as before). The hold ends either way.
    size_t flushInto(FrameQueue& q) {
        size_t n = 0;
        VideoQueueItem item;
        while (held_.pop(item)) { q.push(item); ++n; }
        on_ = false;
        return n;
    }

    void cancel() { held_.clear(); on_ = false; }

private:
    FrameQueue held_;
    bool on_;
    unsigned skipped_;
    bool overflowed_;
};

}  // namespace nbt

#endif  // NBT_VIDEO_REBUILD_HOLD_HPP

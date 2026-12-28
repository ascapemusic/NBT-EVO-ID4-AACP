// The speed limit sign's fade in the cluster (2026-12-21).
// SPDX-License-Identifier: GPL-3.0-only
//
// The cluster's drawing has no transparency (a palette of a few colours on the 6WA, opaque pictures on the 6WB), so the
// fade is one step between nothing and the whole sign: the sign dim. A new limit: the old sign dims, the new one comes
// in dim, then whole. A first limit: dim, then whole. No limit any more: dim, then gone. Each step stays kStepMs at
// least (nbt_cluster's loop and the drawing itself add about 0.6 s: a change takes about 2 s). Without fade: at once.
#pragma once

namespace signfade {

enum Level { kNone = 0, kDim = 1, kFull = 2 };
const long long kStepMs = 300;

struct State {
    int shown;        // the limit drawn, 0 = no sign
    int level;        // Level
    long long since;  // when the last step began
    State() : shown(0), level(kNone), since(0) {}
};

// One step towards target (0 or less = no sign) at time now (ms). Returns true when what is to be drawn changed.
inline bool step(State& s, int target, long long now, bool fade) {
    const int was = s.shown, wasLevel = s.level;
    if (target < 0) target = 0;
    if (!fade) {
        s.shown = target;
        s.level = target ? kFull : kNone;
    } else if (target != s.shown) {
        if (s.level == kFull) {                                  // the old sign dims first
            s.level = kDim;
            s.since = now;
        } else if (s.level == kNone || now - s.since >= kStepMs) {   // then the new one comes in, dim
            s.shown = target;
            s.level = target ? kDim : kNone;
            s.since = now;
        }
    } else if (s.level == kDim && now - s.since >= kStepMs) {
        s.level = kFull;
    }
    if (!s.shown) s.level = kNone;
    return s.shown != was || s.level != wasLevel;
}

}  // namespace signfade

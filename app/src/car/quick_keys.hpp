// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_QUICK_KEYS_HPP
#define CAR_QUICK_KEYS_HPP

// iDrive's keys 1 to 8: MOST FBlock 0x15 (the keys at the head unit, instance 0C in a car with iDrive 6) fkt 0xC02, Status,
// one byte for each key: 0 not touched, 1 touched, 2 pressed. Not seen in a car with iDrive 4 yet: hence any instance, and
// the first messages go to the log as they are. Only listened to; iDrive does with the keys what it always does.

#include "most/client.hpp"

#include <stdint.h>
#include <stdio.h>

namespace nbt {
namespace car {

typedef void (*QuickKeyCb)(int key, bool down, void* user);   // 1 to 8; on the DSI callback thread (most/client.hpp)

class QuickKeys {
public:
    enum { kKeys = 8, kRawLines = 40 };
    QuickKeys() : pressed_(0), logged_(0), cb_(NULL), user_(NULL) {}

    // Before the client's start(). False: the client has no room for the route.
    bool attach(most::Client& client, QuickKeyCb cb, void* user) {
        cb_ = cb;
        user_ = user;
        return client.addRoute(0x15, most::kAny, 0xC02, most::kOpStatus, &QuickKeys::tramp, this) &&
               client.addLinkListener(&QuickKeys::linkTramp, this);
    }

private:
    static void tramp(const most::View& m, void* self) { static_cast<QuickKeys*>(self)->onKeys(m); }
    static void linkTramp(most::LinkState s, void* self) { if (s != most::kUp) static_cast<QuickKeys*>(self)->pressed_ = 0; }
    void onKeys(const most::View& m) {
        if (logged_ < kRawLines) {
            ++logged_;
            printf("[Keys 1-8] 15/%02X fkt=C02 len=%u:", m.inst, (unsigned)m.len);
            for (size_t i = 0; m.data && i < m.len && i < 16; ++i) printf(" %02x", m.data[i]);
            printf("\n");
        }
        if (!m.data || !m.len || m.len > kKeys) return;
        unsigned now = 0;
        for (size_t i = 0; i < m.len; ++i) {
            if (m.data[i] > 2) return;                     // not what we know
            if (m.data[i] == 2) now |= 1u << i;
        }
        const unsigned was = pressed_;
        pressed_ = now;
        for (int i = 0; i < kKeys; ++i) {
            if (!((now ^ was) >> i & 1u)) continue;
            const bool down = (now >> i & 1u) != 0;
            if (down) printf("[Keys 1-8] key %d pressed\n", i + 1);
            if (cb_) cb_(i + 1, down, user_);
        }
    }

    unsigned pressed_;
    unsigned logged_;
    QuickKeyCb cb_;
    void* user_;
};

} // namespace car
} // namespace nbt

#endif

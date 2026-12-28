// SPDX-License-Identifier: GPL-3.0-only
// BACK that changes nothing on an Android phone (an app's first page) -> its home screen (carplay/back_home.h; for CarPlay
// nbt-carplay does it itself). The key comes on the DSI thread, the picture on the session's, poll() from the main loop.
#ifndef NBT_AA_BACK_HOME_HPP
#define NBT_AA_BACK_HOME_HPP
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include "carplay/back_home.h"
namespace nbt {
class AaBackHome {
public:
    AaBackHome() : picture_(0) { pthread_mutex_init(&m_, NULL); b_.state = 0; b_.at = 0; b_.from = 0; }
    void frame(const uint8_t* p, size_t n) {   // one H.264 frame with its start codes; SPS or the key frame comes first
        bool key = false;
        for (size_t i = 0; i + 3 < n && i < 256; ++i) {
            if (p[i] || p[i + 1] || p[i + 2] != 1) continue;
            const int t = p[i + 3] & 31;
            key = t == 5 || t == 7;
            if (key || t == 1) break;
        }
        pthread_mutex_lock(&m_);
        picture_ += back_home_frame((unsigned)n, key);
        pthread_mutex_unlock(&m_);
    }
    void back(long long now) {                 // a short BACK went to the phone
        if (back_home_off()) return;
        pthread_mutex_lock(&m_);
        back_home_key(&b_, 1, now, picture_);
        back_home_key(&b_, 0, now, picture_);
        pthread_mutex_unlock(&m_);
    }
    void other() {                             // any other key, turn or touch: no longer about that BACK
        pthread_mutex_lock(&m_);
        back_home_other(&b_);
        pthread_mutex_unlock(&m_);
    }
    int poll(long long now, unsigned* changed) {   // 0 nothing, 1 the picture changed, 2 it stayed: ask for the home screen
        pthread_mutex_lock(&m_);
        const int r = back_home_due(&b_, now, picture_, changed);
        pthread_mutex_unlock(&m_);
        return r;
    }
private:
    pthread_mutex_t m_;
    back_home b_;
    unsigned picture_;
};
}  // namespace nbt
#endif

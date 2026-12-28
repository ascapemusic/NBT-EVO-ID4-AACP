// SPDX-License-Identifier: GPL-3.0-only
// Waze's arrow, distance and speed limit sign for the instrument cluster, read off the phone's picture (screen_nav.cpp).
#ifndef NBT_CLUSTER_SCREEN_NAV_HPP
#define NBT_CLUSTER_SCREEN_NAV_HPP
#include <pthread.h>
#include <stdint.h>
namespace nbt {
class ScreenNav {
public:
    // The picture on the screen: w x h luma, and its chroma as NV12 (w x h/2). False: there is none right now.
    typedef bool (*Picture)(uint8_t* y, uint8_t* uv, int w, int h, void* user);
    ScreenNav() : running_(false), stop_(false), sign_only_(false), get_(0), user_(0), w_(0), h_(0) {}
    void start(Picture get, void* user, int w, int h, bool signOnly = false);   // with a session; signOnly: Android Auto
    void stop();                                         // waits for its thread; what it wrote goes away
private:
    static void* entry(void* self);
    void run();
    pthread_t thread_;
    bool running_;
    volatile bool stop_;
    bool sign_only_;
    Picture get_;
    void* user_;
    int w_, h_;
};
}  // namespace nbt
#endif

// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// CarPlay on iDrive 4: a program of its own (nbt-carplay) talks to the iPhone; its picture comes here for the decoder and
// the screen, the controller's keys go there. TCP on 127.0.0.1, nbt-aad listens. Messages both ways:
// {type, 0, 0, 0, length (32 bit, big-endian), data}.
//   from nbt-carplay: C session up, E session over, P SPS+PPS (Annex B), V one picture (Annex B), X iDrive gets the screen,
//                     A 1/0 the car is to play CarPlay's sound / no longer
//   to it:            K key line ("R 65536 <steps>", "K <Android key code> <1|0>"), F send a key frame,
//                     S 1/0 CarPlay / iDrive has the screen, N Android Auto is running, no CarPlay now,
//                     A what came of it (carplay_sound.hpp, Answer), D end the session, an Android phone takes over,
//                     L the car's volume for CarPlay's sound and its minimum, a byte each
#ifndef NBT_CARPLAY_LINK_HPP
#define NBT_CARPLAY_LINK_HPP

#include "aa_session.hpp"

#include <pthread.h>
#include <stdint.h>
#include <vector>

namespace nbt {

#define NBT_CARPLAY_PORT 30569

class CarplayLink : public ExternalPhone {
public:
    struct Callbacks {
        bool (*up)(void* user);      // an iPhone's session starts; false = not now (asked again by service())
        void (*down)(void* user);    // only after an up() that said true
        void (*config)(const uint8_t* data, size_t n, void* user);
        void (*picture)(std::vector<uint8_t>& data, size_t n, void* user);
        void (*leave)(void* user);
        void* user;
    };
    CarplayLink();
    bool start(uint16_t port, const Callbacks& cb);
    // Before start(). Called with false at a session's end too; without it CarPlay is told that the car has no way for its sound.
    void setSound(void (*sound)(bool on, void* user), void* user) { sound_ = sound; soundUser_ = user; }
    void soundAnswer(int answer);
    void level(int level, int min);   // 0..255 each; told again to a nbt-carplay that comes later
    void service();               // main loop: a refused session is tried again
    void giveWay();               // the running session is over for us at once, and nbt-carplay ends it
    void shown(bool carplay);     // who has the screen; sent when it changes

    // ExternalPhone (any thread)
    virtual void key(uint32_t code, bool down);
    virtual void turn(uint32_t code, int steps);
    virtual void focus(bool projected);

private:
    static void* threadStub(void* self);
    void loop();
    void serve(int fd);
    void begin();                 // session_mutex_ held
    void end();                   // session_mutex_ held
    void send(char type, const void* data, size_t n);

    Callbacks cb_;
    void (*sound_)(bool on, void* user);
    void* soundUser_;
    int listen_;
    pthread_mutex_t out_mutex_;       // fd_ and whole messages out
    int fd_;
    int shown_;                       // last sent: -1 nothing yet
    int level_, min_;                 // the car's volume, -1 not known; under out_mutex_
    pthread_mutex_t session_mutex_;   // the two flags and all callbacks
    bool wanted_, granted_;
    bool told_;
};

} // namespace nbt
#endif

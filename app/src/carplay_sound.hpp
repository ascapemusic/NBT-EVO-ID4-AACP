// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// CarPlay's own sound on iDrive 4: nbt-carplay plays into the browser's input, and the car lets that be heard while the
// browser's connection b8 is built. nbt-carplay asks (carplay_link.hpp, 'A'), this asks the car's ConnectionMaster (MOST
// function block 03) and tells what came of it. The source that played before is muted meanwhile and comes back with the
// removal. Never seen on an iDrive 4 yet: the requests are the original NBT's, where they work.
//   want()                    any thread
//   onMessage(), onRegistry() the MOST callback thread: they only note things
//   service(), release()      main's thread: the only ones that send and tell
#ifndef NBT_CARPLAY_SOUND_HPP
#define NBT_CARPLAY_SOUND_HPP

#include "most/client.hpp"
#include "most/connmaster.hpp"

#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <unistd.h>
#include <vector>

namespace nbt {

class CarplaySound {
public:
    enum Answer { kOff = 1, kOn = 2, kFailed = 3, kLeft = 4 };   // cp.h LINK_SOUND_*; kLeft: another source chosen in iDrive
    enum { kConn = most::connmaster::kConnBrowserFront, kPhoneMusic = 0x0C7, kAnswerMs = 2000, kSettleMs = 1500, kRemoveTries = 3, kMissingMs = 20000 };
    typedef void (*Tell)(Answer a, void* user);

    CarplaySound() : most_(NULL), tell_(NULL), user_(NULL), wake_(NULL), state_(kIdle), want_(false), addr_(0), inst_(0), handle_(0), at_(0),
                     tries_(0), result_(0), code_(-1), table_(false), here_(false), seenHere_(false), under_(0), base_(0), leftover_(false), missing_(0), anew_(false) {
        pthread_mutex_init(&m_, NULL);
    }

    // Before the client starts. `record`: a file in RAM that is there while b8 may be built, so that a killed run's is taken back.
    bool attach(most::Client& c, const char* record, Tell tell, void* user, volatile sig_atomic_t* wake = NULL) {
        namespace cm = most::connmaster;
        record_ = record;
        leftover_ = access(record, F_OK) == 0;
        tell_ = tell;
        wake_ = wake;
        user_ = user;
        if (!c.allowHeadUnit(cm::kFBlock, cm::kFktBuild, cm::kFktRemove) || !c.addRoute(cm::kFBlock, most::kAny, cm::kFktBuild, most::kAny, &message, this) ||
            !c.addRoute(cm::kFBlock, most::kAny, cm::kFktRemove, most::kAny, &message, this) ||
            !c.addRoute(cm::kFBlock, most::kAny, cm::kFktTable, most::kOpStatus, &message, this) || !c.addRegistryListener(&registry, this)) return false;
        most_ = &c;
        return true;
    }

    void want(bool on) {
        pthread_mutex_lock(&m_);
        want_ = on;
        if (on) anew_ = true;
        pthread_mutex_unlock(&m_);
    }

    void service(uint32_t now) {
        if (!most_) return;
        int say = 0;
        pthread_mutex_lock(&m_);
        if (leftover_ && addr_ && most_->state() == most::kUp && state_ == kIdle) {
            printf("[CarPlay] an earlier run left the car on CarPlay's sound: taken back\n");
            leftover_ = false;
            startRemove(now);
        }
        const uint32_t age = now - at_;
        if (addr_ && most_->state() == most::kUp) missing_ = 0;
        else if (!missing_) missing_ = now ? now : 1;
        switch (state_) {
        case kIdle:
            if (!want_) break;
            if (missing_) {
                // nbt-aad has just started, or MOST is coming back: no refusal yet, nbt-carplay asks again in a second. After three
                // refusals it gives its sound up for good.
                const bool yet = now - missing_ < (uint32_t)kMissingMs;
                printf("[CarPlay] sound: the car's ConnectionMaster is not there%s\n", yet ? " yet" : "");
                want_ = false;
                say = yet ? kOff : kFailed;
                break;
            }
            FILE* f;
            if ((f = fopen(record_.c_str(), "w")) != NULL) fclose(f);
            here_ = seenHere_ = false;
            state_ = kBuilding;   // first: the answer may be faster than send()
            if (!request(true, now)) { startRemove(now); want_ = false; say = kFailed; }
            break;
        case kBuilding:
            if (result_ > 0 || (table_ && here_)) {
                printf("[CarPlay] sound: the car plays CarPlay after %u ms (%s)\n", (unsigned)age, result_ > 0 ? "answer" : "table");
                state_ = kBuilt;
                anew_ = false;
                at_ = now;
                base_ = 0;
                say = kOn;
            } else if (result_ < 0 || age >= kAnswerMs) {
                printf("[CarPlay] sound: the car %s (code %d)\n", result_ < 0 ? "refuses" : "does not answer", code_);
                startRemove(now);
                if (want_) say = kFailed;
                want_ = false;
            }
            break;
        case kBuilt:
            if (!want_) { startRemove(now); break; }
            if (seenHere_ && !here_) {
                printf("[CarPlay] sound: the car took the connection away\n");
                state_ = kIdle;
                unlink(record_.c_str());
                want_ = false;
                say = kOff;
            } else if (anew_) {   // off and on again before this looked: it is still built, but nbt-carplay waits for the answer
                anew_ = false;
                say = kOn;
            } else if (age >= kSettleMs && table_ && under_ && under_ != base_) {
                // under it: the source that comes back later. The phone's own Bluetooth music comes and goes by itself.
                if (base_ && base_ != kPhoneMusic && under_ != kPhoneMusic) {
                    printf("[CarPlay] sound: the car's own source went from %03x to %03x: chosen in iDrive\n", (unsigned)base_, (unsigned)under_);
                    say = kLeft;
                }
                base_ = under_;
            }
            break;
        case kRemoving:
            if (result_ > 0 || (table_ && !here_)) {
                state_ = kIdle;
                unlink(record_.c_str());
            } else if (result_ < 0 || age >= kAnswerMs) {
                if (++tries_ < kRemoveTries) { request(false, now); break; }
                printf("[CarPlay] sound: the car does not confirm the way back (code %d)\n", code_);
                state_ = kIdle;   // the record stays: the next start tries again
            }
            break;
        }
        pthread_mutex_unlock(&m_);
        if (say && tell_) tell_((Answer)say, user_);
    }

    void release() {   // the program ends
        if (!most_) return;
        pthread_mutex_lock(&m_);
        want_ = false;
        const bool ours = state_ == kBuilding || state_ == kBuilt;
        if (ours) startRemove(0);
        pthread_mutex_unlock(&m_);
        for (int i = 0; ours && i < 10; ++i) {   // 1 s at most
            pthread_mutex_lock(&m_);
            const bool done = result_ != 0;
            if (result_ > 0) unlink(record_.c_str());
            pthread_mutex_unlock(&m_);
            if (done) break;
            usleep(100000);
        }
    }

    bool built() {
        pthread_mutex_lock(&m_);
        const bool b = state_ == kBuilt;
        pthread_mutex_unlock(&m_);
        return b;
    }

    // Built or being built: the car reports the new source's volume before it answers.
    bool ours() {
        pthread_mutex_lock(&m_);
        const bool b = state_ == kBuilt || state_ == kBuilding;
        pthread_mutex_unlock(&m_);
        return b;
    }

private:
    enum State { kIdle, kBuilding, kBuilt, kRemoving };

    // m_ held. An answer that comes at once waits for m_ in its thread, which needs nothing of ours that send() holds.
    bool request(bool build, uint32_t now) {
        handle_ = (uint16_t)(0x4A00 | ((handle_ + 1) & 0xff));   // away from iDrive's own
        result_ = 0;
        code_ = -1;
        table_ = false;
        at_ = now;
        const most::Msg q = most::connmaster::connectionRequest(build, addr_, inst_, handle_, kConn);
        const uint16_t h = handle_;
        pthread_mutex_unlock(&m_);
        const bool ok = most_->send(q);
        pthread_mutex_lock(&m_);
        if (!ok) printf("[CarPlay] sound: request %04x not sent\n", (unsigned)h);
        return ok;
    }
    void startRemove(uint32_t now) {
        state_ = kRemoving;
        tries_ = 0;
        request(false, now);
    }

    static void registry(const std::vector<most::RegistryEntry>& reg, void* self) { static_cast<CarplaySound*>(self)->onRegistry(reg); }
    void onRegistry(const std::vector<most::RegistryEntry>& reg) {
        pthread_mutex_lock(&m_);
        const uint16_t was = addr_;
        addr_ = 0;
        for (size_t i = 0; i < reg.size() && !addr_; ++i)
            if ((reg[i].key >> 8) == most::connmaster::kFBlock) { addr_ = reg[i].address; inst_ = (uint8_t)reg[i].key; }
        const bool changed = addr_ != was;
        const unsigned a = addr_, n = inst_;
        pthread_mutex_unlock(&m_);
        if (changed) printf("[CarPlay] sound: ConnectionMaster 03/%02X at %04X\n", n, a);
    }

    static void message(const most::View& v, void* self) { static_cast<CarplaySound*>(self)->onMessage(v); }
    void onMessage(const most::View& v) {
        namespace cm = most::connmaster;
        const uint16_t me = most_->selfAddress();
        pthread_mutex_lock(&m_);
        if (v.fkt == cm::kFktTable) {
            // 00 00, then for each connection its number (16 bits, high byte first) and state: 0 plays, 4 muted by another
            if (v.len >= 2 && (v.len - 2) % 3 == 0) {
                table_ = true;
                here_ = false;
                under_ = 0;
                for (size_t i = 2; i + 3 <= v.len; i += 3) {
                    const uint16_t id = (uint16_t)(v.data[i] << 8 | v.data[i + 1]);
                    if (id == kConn) here_ = v.data[i + 2] == 0 || state_ != kBuilding;
                    else if (v.data[i + 2] == 4 && !under_) under_ = id;
                }
                if (here_) seenHere_ = true;
            }
        } else if (v.fkt == (state_ == kRemoving ? cm::kFktRemove : cm::kFktBuild) && (state_ == kRemoving || state_ == kBuilding) && result_ == 0) {
            const bool ours = cm::resultAckHandle(v.data, v.len) == (int)handle_;
            if (v.op == cm::kOpResultAck && ours) result_ = 1;
            else if ((v.op == cm::kOpErrorAck && ours) || (v.op == cm::kOpError && me && v.dst == me)) {
                const size_t at = v.op == cm::kOpErrorAck ? 2 : 0;
                code_ = v.len > at ? v.data[at] : -1;
                result_ = -1;
            }
        }
        if (wake_ && state_ != kIdle) *wake_ = 1;
        pthread_mutex_unlock(&m_);
    }

    most::Client* most_;
    Tell tell_;
    void* user_;
    volatile sig_atomic_t* wake_;   // set when there is something for service()
    std::string record_;
    pthread_mutex_t m_;     // everything below
    State state_;
    bool want_;
    uint16_t addr_;
    uint8_t inst_;
    uint16_t handle_;
    uint32_t at_;
    int tries_, result_, code_;
    bool table_, here_, seenHere_;   // a table came since the last request; b8 is in the newest one; was in one since the build
    uint16_t under_, base_;
    bool leftover_;
    uint32_t missing_;   // since when there is no ConnectionMaster, 0: it is there
    bool anew_;          // asked for since the last answer
};

} // namespace nbt
#endif

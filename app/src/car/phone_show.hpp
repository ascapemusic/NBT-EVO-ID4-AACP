// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
// iDrive goes on showing the iPhone as its telephone while CarPlay has its calls and its sound (id4_bt.cpp, PhoneSound, has
// closed the car's own hands-free link to it then). Car tested on the original NBT.
// iDrive 4's own program has the same function blocks, functions and layouts; not yet tried on this unit.
//
// iDrive decides from two things, both Status messages of the head unit's Bluetooth and telephone programs to iDrive:
// - FBlock 50 inst 02 (the Bluetooth telephone; inst 01 is the car's own telephone) fkt 700 and a few more: kShow
// - FBlock 54 inst 00 fkt C10, the paired phones, one of them with its telephone service
// The same is sent from here, only while the setting is on:
// - shown: from the moment the hands-free link is closed, again whenever those programs tell iDrive the truth. A phone that
//   really is the car's telephone (700 = 01 from the unit itself) ends it, nothing is sent then.
// - over: the link is given back after CarPlay and the phone connects by itself: no change on the screen. Not connected
//   kLateMs after that (the phone left): the truth is sent.
// - the mark file keeps it over a restart of our program.
// 446 (a call runs) is never sent. Of the device list only the iPhone's own record is changed. Addresses are never logged.
#ifndef CAR_PHONE_SHOW_HPP
#define CAR_PHONE_SHOW_HPP
#include "most/client.hpp"
#include "most/registry.hpp"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <unistd.h>
#include <vector>

namespace nbt {
namespace car {

struct ShowStatus { uint16_t fkt; uint8_t n; uint8_t on[5], off[5]; };
enum { kShowN = 7 };
inline const ShowStatus* showTable() {
    static const ShowStatus t[kShowN] = {
        { 0x703, 5, { 0x00, 0x00, 0x01, 0x01, 0x01 }, { 0x00, 0x00, 0x01, 0x00, 0x00 } },
        { 0x700, 1, { 0x01 }, { 0x00 } },                              // PhoneConnectionStatus
        { 0x425, 1, { 0x00 }, { 0x05 } },
        { 0xC70, 1, { 0x03 }, { 0x00 } },
        { 0xC92, 2, { 0x01, 0x01 }, { 0x00, 0x00 } },
        { 0x427, 1, { 0x01 }, { 0x00 } },
        { 0x423, 4, { 0x00, 0x00, 0x0A, 0x00 }, { 0x00, 0x00, 0x63, 0x00 } },
    };
    return t;
}

// "aa:bb:cc:dd:ee:ff" (with or without quotes, colons or not)
inline bool readBtAddress(const char* path, uint8_t a[6]) {
    char b[64];
    FILE* f = fopen(path, "r");
    if (!f) return false;
    const bool got = fgets(b, sizeof(b), f) != NULL;
    fclose(f);
    int n = 0;
    for (const char* p = b; got && *p && n < 12; ++p) {
        const char c = *p;
        const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0) continue;
        a[n / 2] = (uint8_t)(n % 2 ? a[n / 2] << 4 | v : v);
        ++n;
    }
    return n == 12;
}

class PhoneShow {
public:
    enum { kQuietMs = 300, kLateMs = 25000, kAskMs = 5000, kAgainMs = 5000, kTel = 0x0E, kWord = 13, kInst = 0x02, kUnitLo = 0x1000, kUnitHi = 0x2FFF };

    PhoneShow() : most_(NULL), unit50_(0), unit54_(0), hmi_(0), real_(-1), told_(false), heardMs_(0), shown_(false), askedList_(false),
                  askedTel_(false), started_(false), startMs_(0), late_(false), lateMs_(0), warned_(false), relinked_(false),
                  failed_(false), failMs_(0) {
        pthread_mutex_init(&m_, NULL);
        memset(have_, 0, sizeof(have_));
        memset(addr_, 0, sizeof(addr_));
    }

    // Before the client starts. `phone`: id4_bt's file with the iPhone's address, there while its hands-free link is closed for
    // CarPlay. `mark`: ours.
    bool attach(most::Client& c, const std::string& phone, const std::string& mark) {
        phone_ = phone;
        mark_ = mark;
        shown_ = readBtAddress(mark_.c_str(), addr_);
        if (!c.addRoute(0x50, kInst, most::kAny, most::kOpStatus, &onTel, this) ||
            !c.addRoute(0x54, 0x00, 0xC10, most::kOpStatus, &onList, this) || !c.addRegistryListener(&onRegistry, this)) return false;
        bool ok = c.allowExact(0x54, 0x00, 0xC10, most::kOpStatus, kUnitLo, kUnitHi) &&
                  c.allowExact(0x54, 0x00, 0x001, most::kOpSet, kUnitLo, kUnitHi) &&       // its notification, of C10 only
                  c.allowExact(0x50, kInst, 0x700, most::kOpGet, kUnitLo, kUnitHi);
        for (int i = 0; ok && i < kShowN; ++i) ok = c.allowExact(0x50, kInst, showTable()[i].fkt, most::kOpStatus, kUnitLo, kUnitHi);
        if (ok) most_ = &c;
        return ok;
    }

    bool shown() const { return shown_; }
    int real() { pthread_mutex_lock(&m_); const int r = real_; pthread_mutex_unlock(&m_); return r; }   // -1: not heard
    unsigned hmi() { pthread_mutex_lock(&m_); const unsigned h = hmi_; pthread_mutex_unlock(&m_); return h; }

    // Main loop. carplay: a CarPlay session with its own sound runs. off: the setting is Off, so iDrive is told the truth at once.
    void service(uint32_t now, bool carplay, bool off = false) {
        if (!most_) return;
        if (most_->state() != most::kUp) {         // our address may be another one after it: asked for again
            if (askedList_ || askedTel_) relinked_ = true;
            askedList_ = askedTel_ = false;
            return;
        }
        if (!started_) { started_ = true; startMs_ = now; }
        pthread_mutex_lock(&m_);
        const bool real = real_ == 1, noTel = real_ < 0, noList = list_.empty(), told = told_, quiet = !hmi_ || now - heardMs_ >= (uint32_t)kQuietMs;
        const unsigned u50 = unit50_, u54 = unit54_;
        pthread_mutex_unlock(&m_);
        if (!askedList_ && u54 && (noList || relinked_)) { askedList_ = true; relinked_ = false; notify(u54, true); }
        if (!askedTel_ && noTel && u50 && now - startMs_ >= (uint32_t)kAskMs) {
            askedTel_ = true;
            most::Msg q = msg(u50, 0x50, kInst, 0x700, most::kOpGet);
            most_->send(q);
        }
        if (real) {
            if (shown_) { mark(false); printf("[Phone] a phone really is the car's telephone: iDrive has the truth\n"); }
            late_ = false;
            return;
        }
        if (failed_ && now - failMs_ < (uint32_t)kAgainMs) return;
        failed_ = false;
        uint8_t a[6];
        const bool closed = readBtAddress(phone_.c_str(), a);
        if (closed && carplay) {
            late_ = false;
            if (!quiet || (shown_ && !told && !memcmp(a, addr_, 6))) return;
            memcpy(addr_, a, 6);
            if (!tell(true)) { failed_ = true; failMs_ = now; }
            else if (!shown_) mark(true);
            return;
        }
        if (off && shown_) {
            late_ = false;
            if (tell(false)) mark(false);
            else { failed_ = true; failMs_ = now; }
            return;
        }
        if (!shown_ || closed) return;             // over, not given back yet
        if (!late_) { late_ = true; lateMs_ = now; }
        if (now - lateMs_ < (uint32_t)kLateMs) return;
        late_ = false;                             // iDrive's address not known (we were killed): once more later
        if (tell(false)) mark(false);
    }

    // At our end: the truth.
    void stop() {
        if (!most_ || most_->state() != most::kUp) return;
        if (askedList_ && unit54_) notify(unit54_, false);
        if (!shown_) return;
        if (real() == 1 || tell(false)) mark(false);
    }

private:
    static most::Msg msg(unsigned dst, uint8_t fblock, uint8_t inst, uint16_t fkt, uint8_t op) {
        most::Msg m;
        m.txType = 0; m.varTag = 1; m.varVal = 0; m.hdrTag = 0xFFFFu;
        m.dst = (uint16_t)dst; m.src = 0; m.fblock = fblock; m.inst = inst; m.fkt = fkt; m.opType = op;
        return m;
    }
    void notify(unsigned unit, bool set) {         // the unit's device list, to us as well: it answers with the present one
        const unsigned me = most_->selfAddress();
        const uint8_t d[5] = { (uint8_t)(set ? 1 : 2), (uint8_t)(me >> 8), (uint8_t)me, 0x0C, 0x10 };
        most::Msg m = msg(unit, 0x54, 0x00, 0x001, most::kOpSet);
        m.data.assign(d, d + 5);
        most_->send(m);
    }
    // the iPhone's record with its telephone service connected; the address in either order
    static bool listOn(std::vector<uint8_t>& l, const uint8_t a[6]) {
        uint8_t r[6];
        for (int i = 0; i < 6; ++i) r[i] = a[5 - i];
        for (size_t i = 0; i + kWord < l.size(); ++i)
            if (!memcmp(&l[i], a, 6) || !memcmp(&l[i], r, 6)) { l[i + kWord] |= (uint8_t)kTel; return true; }
        return false;
    }
    bool tell(bool on) {
        uint8_t v[kShowN][5];
        const ShowStatus* t = showTable();
        pthread_mutex_lock(&m_);
        const unsigned to = hmi_;
        std::vector<uint8_t> list = list_;
        for (int i = 0; i < kShowN; ++i) memcpy(v[i], !on ? t[i].off : have_[i] ? up_[i] : t[i].on, 5);
        told_ = false;
        pthread_mutex_unlock(&m_);
        if (!to) {
            if (!warned_) printf("[Phone] iDrive's address is not known yet: it is not told about the iPhone\n");
            warned_ = true;
            return false;
        }
        warned_ = false;
        const bool changed = on && listOn(list, addr_);
        bool good = true;
        if (!list.empty()) {
            most::Msg m = msg(to, 0x54, 0x00, 0xC10, most::kOpStatus);
            m.varTag = 2;
            m.data = list;
            good = most_->send(m);
        }
        for (int i = 0; i < kShowN; ++i) {
            most::Msg m = msg(to, 0x50, kInst, t[i].fkt, most::kOpStatus);
            m.varTag = 2;
            m.data.assign(v[i], v[i] + t[i].n);
            good = most_->send(m) && good;
        }
        printf("[Phone] iDrive is told: the iPhone is %s (50/02 -> %04X, device list %s): %s\n", on ? "connected" : "gone", to,
               list.empty() ? "not known" : !on ? "as it is" : changed ? "with its telephone" : "without this iPhone", good ? "sent" : "FAILED");
        return good;
    }
    void mark(bool on) {
        shown_ = on;
        if (!on) { unlink(mark_.c_str()); return; }
        if (FILE* f = fopen(mark_.c_str(), "w")) {
            fprintf(f, "%02x:%02x:%02x:%02x:%02x:%02x\n", addr_[0], addr_[1], addr_[2], addr_[3], addr_[4], addr_[5]);
            fclose(f);
        }
    }

    // --- the MOST thread
    static bool unit(uint16_t a) { return a >= kUnitLo && a <= kUnitHi; }
    static void onRegistry(const std::vector<most::RegistryEntry>& reg, void* self) {
        PhoneShow* s = static_cast<PhoneShow*>(self);
        const most::RegistryEntry* tel = most::findRegistryEntry(reg, most::registryKey(0x50, kInst));
        const most::RegistryEntry* bt = most::findRegistryEntry(reg, most::registryKey(0x54, 0x00));
        pthread_mutex_lock(&s->m_);
        if (tel && unit(tel->address)) s->unit50_ = tel->address;
        if (bt && unit(bt->address)) s->unit54_ = bt->address;
        pthread_mutex_unlock(&s->m_);
    }
    // a Status of the unit itself (not our own, seen again), to iDrive or to us
    bool theirs(const most::View& m) const { return unit(m.src) && m.src != most_->selfAddress(); }
    void heard(const most::View& m) {              // under m_
        if (m.dst == most_->selfAddress() || !unit(m.dst)) return;
        hmi_ = m.dst;
        heardMs_ = m.rxMs;
    }
    static void onTel(const most::View& m, void* self) {
        PhoneShow* s = static_cast<PhoneShow*>(self);
        if (!s->most_ || !s->theirs(m)) return;
        const ShowStatus* t = showTable();
        pthread_mutex_lock(&s->m_);
        s->unit50_ = m.src;
        s->heard(m);
        if (m.fkt == 0x700 && m.len >= 1) s->real_ = m.data[0] ? 1 : 0;
        for (int i = 0; i < kShowN; ++i)
            if (m.fkt == t[i].fkt && m.len == t[i].n) {
                if (s->real_ == 1) { memcpy(s->up_[i], m.data, m.len); s->have_[i] = true; }
                if (m.dst != s->most_->selfAddress()) s->told_ = true;
            }
        pthread_mutex_unlock(&s->m_);
    }
    static void onList(const most::View& m, void* self) {
        PhoneShow* s = static_cast<PhoneShow*>(self);
        if (!s->most_ || m.len < 18 || !s->theirs(m)) return;
        pthread_mutex_lock(&s->m_);
        s->unit54_ = m.src;
        s->heard(m);
        s->list_.assign(m.data, m.data + m.len);
        if (m.dst != s->most_->selfAddress()) s->told_ = true;
        pthread_mutex_unlock(&s->m_);
    }

    most::Client* most_;
    std::string phone_, mark_;
    // under m_: what the MOST thread hears
    pthread_mutex_t m_;
    unsigned unit50_, unit54_, hmi_;
    int real_;                                     // 700 from the unit itself
    bool told_;                                    // the unit told iDrive something since we did
    uint32_t heardMs_;
    uint8_t up_[kShowN][5];                        // the last values with a phone really connected
    bool have_[kShowN];
    std::vector<uint8_t> list_;
    // main thread
    bool shown_, askedList_, askedTel_, started_;
    uint32_t startMs_;
    bool late_;
    uint32_t lateMs_;
    bool warned_;
    bool relinked_;                                // the link was lost since the lists were asked for
    bool failed_;                                  // the last telling did not get out: again after kAgainMs
    uint32_t failMs_;
    uint8_t addr_[6];
};

} // namespace car
} // namespace nbt
#endif

// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
// While CarPlay has its own sound and calls, the iPhone's "Telephone" and "Audio" are unticked in the car's Bluetooth settings,
// and ticked again afterwards. With them on, the car connects its hands-free and music links to the iPhone again every one or
// two seconds; id4_bt.cpp closes them each time, but Siri moves to the hands-free link meanwhile and is cut off (MINI F54,
// 2026-12: 147 times in three minutes). Not yet tried in a car.
//
// As iDrive's own Bluetooth menu does it, to the head unit's Bluetooth unit, FBlock 54 inst 00, all StartResultAck (op 6)
// with {handle, address, one byte}:
// - C13 the selection: bits 01 telephone, 02 audio, 04 data services, 08 another service, 10 additional telephone
// - C12 disconnect, C11 connect: 1 telephone, 2 additional telephone, 3 audio. Unticking alone leaves the phone connected.
// The unit answers ResultAck (op D) {handle, ...}, with 00 done / 05 not there as the last byte of C11 and C12. A selection the
// phone has already is not answered.
//
// id4_bt.cpp's file says which iPhone, and how far to go. "both": all off, then disconnected. "tel": Telephone only, as long as
// our iAP2 link over Bluetooth is alive: it needs Audio, and it carries song, calls and directions for the cluster.
// Given back kGraceMs after the session, at our end, and at the next start after a power cut: the file `kept` (on the disk) is
// written before the first request. At once then, as without the ticks the iPhone does not connect and no CarPlay comes.
// What to give back: the driver's last choice in iDrive for this iPhone (file `user`), else Telephone and Audio.
// No Bluetooth address in the log.
#ifndef CAR_PHONE_LINK_HPP
#define CAR_PHONE_LINK_HPP
#include "car/phone_show.hpp"
#include "most/client.hpp"
#include "most/registry.hpp"
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <vector>

namespace nbt {
namespace car {

class PhoneLink {
public:
    enum { kTelBits = 0x11, kAudioBit = 0x02, kSoundBits = 0x13, kKnownBits = 0x1F, kDefault = 0x03, kNone = 0x100 };
    enum { kGraceMs = 4000, kAnswerMs = 3000, kAgainMs = 5000, kTries = 3, kDeafTries = 12, kDropMs = 3000, kDrops = 3, kTicks = 5,
           kConnectMs = 6000, kRoundMs = 60000, kRounds = 5, kEchoMs = 30000, kPhones = 4, kStopMs = 1500 };

    PhoneLink() : most_(NULL), unit_(0), heard_(false), handle_(0), result_(0), linkHandle_(0), linkResult_(0), nextHandle_(0x0100),
                  off_(false), kept_(false), idle_(false), left_(false), back_(0), sent_(kNone), settled_(false), confirmed_(false), offDone_(false),
                  tries_(0), sentMs_(0), over_(false), overMs_(0), drops_(0), dropMs_(0), gone_(false), ticks_(0), giving_(0),
                  givingMs_(0), rounds_(0), roundMs_(0), waits_(false), gaveMs_(0), gave_(false) {
        pthread_mutex_init(&m_, NULL);
        memset(addr_, 0, sizeof(addr_));
    }

    // Before the client starts. dir: a folder on the disk for `kept` and `user`. phone: id4_bt's file. mark: ours, for id4_bt, there
    // while something is off: "tel" or "both".
    bool attach(most::Client& c, const std::string& dir, const std::string& phone, const std::string& mark) {
        keptFile_ = dir + "/phone-ticks.off";
        userFile_ = dir + "/phone-ticks.user";
        phone_ = phone;
        mark_ = mark;
        unlink(mark_.c_str());
        if (!c.addRoute(0x54, 0x00, most::kAny, most::kAny, &onUnit, this) || !c.addRegistryListener(&onRegistry, this)) return false;
        for (int f = kConnect; f <= kSelect; ++f)
            if (!c.allowExact(0x54, 0x00, (uint16_t)f, most::kOpStartResultAck, PhoneShow::kUnitLo, PhoneShow::kUnitHi)) return false;
        most_ = &c;
        std::vector<Choice> left;
        readChoices(keptFile_, left);
        if (!left.empty()) {
            memcpy(addr_, left[0].addr, 6);
            back_ = left[0].sel & kSoundBits ? left[0].sel : (unsigned)kDefault;
            off_ = kept_ = left_ = true;
            setMark("both");
            printf("[Phone] the iPhone's Telephone and Audio were left off in the car's Bluetooth settings: ticked again now\n");
        }
        return true;
    }

    bool off() const { return off_; }

    // Main loop. carplay: a CarPlay session with its own sound runs.
    void service(uint32_t now, bool carplay) {
        if (!most_ || most_->state() != most::kUp) return;
        uint8_t want[6];
        bool both = false;
        const bool cp = carplay && readPhone(want, both);
        pthread_mutex_lock(&m_);
        std::vector<Choice> heard;
        heard.swap(chosen_);
        const bool unit = unit_ != 0;
        pthread_mutex_unlock(&m_);
        for (size_t i = 0; i < heard.size(); ++i) chosen(heard[i], now, cp);
        if (!unit) return;                          // the kept file stays until there is somebody to ask
        if (!cp) idle_ = false;
        if (cp && (!off_ || !memcmp(want, addr_, 6))) { take(now, want, both); return; }
        if (off_) give(now, cp);
    }

    // At our end: given back now. Without an answer the kept file stays, for the next start.
    void stop() {
        if (!off_ || !most_ || most_->state() != most::kUp) return;
        pthread_mutex_lock(&m_);
        const bool unit = unit_ != 0;
        pthread_mutex_unlock(&m_);
        if (!unit) return;
        const bool known = giving_ > 0;             // the ticks are back already
        if (!known) select(back_, 0);
        for (int ms = 0; !known && ms < kStopMs; ms += 50) {
            if (answer(result_) != 0) break;
            usleep(50000);
        }
        const bool done = known || answer(result_) == 1 || (!offDone_ && !left_);
        connect(false);
        printf("[Phone] %s\n", done ? "given back" : "no answer: given back at the next start");
        if (done) { keep(false); setMark(NULL); off_ = false; }
    }

private:
    enum { kConnect = 0xC11, kDisconnect = 0xC12, kSelect = 0xC13, kList = 0xC10 };
    struct Choice { uint8_t addr[6]; unsigned sel; };

    // --- the main thread
    bool readPhone(uint8_t a[6], bool& both) const {
        if (!readBtAddress(phone_.c_str(), a)) return false;
        char b[64] = "";
        FILE* f = fopen(phone_.c_str(), "r");
        if (!f) return false;
        if (!fgets(b, sizeof(b), f)) b[0] = 0;
        fclose(f);
        both = strstr(b, " both") != NULL;
        return true;
    }
    static bool valid(unsigned s) { return !(s & ~(unsigned)kKnownBits) && (s & kTelBits) != kTelBits; }

    void take(uint32_t now, const uint8_t want[6], bool both) {
        over_ = false;
        giving_ = 0;
        waits_ = false;
        rounds_ = 0;
        if (idle_) return;
        if (!off_) {
            memcpy(addr_, want, 6);
            back_ = before(want);
            if (!(back_ & kSoundBits)) {
                idle_ = true;
                printf("[Phone] the driver has Telephone and Audio unticked for this iPhone (selection %02X): left alone\n", back_);
                return;
            }
        }
        const unsigned sel = back_ & ~(unsigned)(both ? kSoundBits : kTelBits);
        if (!off_) {
            if (sel == back_) return;               // Audio alone is ticked: later, with "both"
            keep(true);                             // first: after a power cut in between it is only given back
            off_ = true;
            offDone_ = left_ = false;
            sent_ = kNone;
            ticks_ = 0;
        }
        setMark(both ? "both" : "tel");
        if (sent_ != sel) { drops_ = 0; gone_ = false; }
        if (!ask(now, sel)) return;
        if (confirmed_) offDone_ = true;
        if (!both || gone_) return;
        const int r = drops_ ? answer(linkResult_) : 0;
        if (r == 1) { gone_ = true; printf("[Phone] the iPhone is off the car's Bluetooth while CarPlay runs\n"); return; }
        if (drops_ && now - dropMs_ < (uint32_t)kDropMs) return;
        if (drops_ >= kDrops) { gone_ = true; printf("[Phone] the car did not say that the iPhone is disconnected\n"); return; }
        ++drops_;
        dropMs_ = now;
        const bool ok = link(kDisconnect, 3);
        printf("[Phone] the iPhone is disconnected from the car's Bluetooth (%d): %s\n", drops_, ok ? "sent" : "FAILED");
    }

    void give(uint32_t now, bool other) {           // other: another iPhone's session has begun
        if (!over_) { over_ = true; overMs_ = now; if (sent_ != back_) giving_ = 0; }
        // another session of the same iPhone may follow at once. Not after our start (nothing sent yet).
        if (!giving_ && sent_ != kNone && sent_ != back_ && !other && now - overMs_ < (uint32_t)kGraceMs) return;
        if (waits_) {
            if (now - roundMs_ < (uint32_t)kRoundMs) return;
            waits_ = false;
            sent_ = kNone;
        }
        if (!giving_) {
            if (!ask(now, back_)) return;
            // It did take them off, so it has to answer. Left off before our start: refused is not given back either; silence
            // may be that the phone has them already.
            if (!confirmed_ && (offDone_ || (left_ && answer(result_) < 0))) {
                // another iPhone waits for this: one try is enough then, the file is there for the next start
                if (++rounds_ < kRounds && (offDone_ || !other)) { waits_ = true; roundMs_ = now; return; }
                printf("[Phone] not given back: tried again at the next start\n");
                off_ = false;                       // the kept file stays
                setMark(NULL);
                return;
            }
            keep(false);
            giving_ = 1;
            givingMs_ = now;
            if (back_ & kAudioBit) { link(kConnect, 3); return; }   // first: the iPhone's data link, which CarPlay starts with, comes with it
        }
        if ((back_ & kAudioBit) && !answer(linkResult_) && now - givingMs_ < (uint32_t)kConnectMs) return;
        connect(true);
        printf("[Phone] Telephone and Audio are ticked for the iPhone as before (selection %02X)\n", back_);
        gave_ = true;
        gaveMs_ = now;
        off_ = false;
        setMark(NULL);
    }
    void connect(bool telOnly) {
        if (!telOnly && (back_ & kAudioBit)) link(kConnect, 3);
        if (back_ & 0x01) link(kConnect, 1);
        else if (back_ & 0x10) link(kConnect, 2);
    }

    // The driver's request in iDrive's menu, seen on its way.
    void chosen(const Choice& c, uint32_t now, bool cp) {
        if (!valid(c.sel)) return;
        const bool ours = off_ && !memcmp(c.addr, addr_, 6);
        if (ours) {
            if (!(c.sel & kSoundBits)) return;      // iDrive's echo of ours, not a choice
            // what he ticks now is added to what he had
            const unsigned was = back_;
            back_ = c.sel | (was & ~(unsigned)(c.sel & kTelBits ? kTelBits : 0));
            offDone_ = left_ = confirmed_ = false;  // his own request gives them back: ours may stay without an answer
            if (cp) {
                if (back_ != was) keep(true);
                if (ticks_ < kTicks) { ++ticks_; sent_ = kNone; printf("[Phone] ticked in iDrive during CarPlay (selection %02X): kept for later, off again\n", c.sel); }
                else if (ticks_ == kTicks) { ++ticks_; printf("[Phone] ticked in iDrive again and again: left on\n"); }
            }
            remember(c.addr, back_);
            return;
        }
        if (!c.sel && gave_ && now - gaveMs_ < (uint32_t)kEchoMs) return;
        idle_ = false;
        remember(c.addr, c.sel);
    }

    // What the iPhone had before: the driver's choice if one was seen, else both. The other ticks as the car's list has them.
    unsigned before(const uint8_t a[6]) {
        std::vector<Choice> v;
        readChoices(userFile_, v);
        for (size_t i = 0; i < v.size(); ++i) if (!memcmp(v[i].addr, a, 6)) return v[i].sel;
        uint8_t r[6];
        for (int i = 0; i < 6; ++i) r[i] = a[5 - i];
        unsigned sel = kDefault;
        pthread_mutex_lock(&m_);
        const std::vector<uint8_t> l = list_;
        pthread_mutex_unlock(&m_);
        for (size_t i = 0; i + 13 < l.size(); ++i) {
            if (memcmp(&l[i], a, 6) && memcmp(&l[i], r, 6)) continue;
            // a word with four bits per service, the highest of them: ticked. Telephone and Audio are not taken from here: on the
            // original NBT they followed what was connected.
            const uint8_t low = l[i + 13], mid = l[i + 12], high = l[i + 11];
            if (mid & 0x08) sel |= 0x04;
            if (mid & 0x80) sel |= 0x08;
            if ((high & 0x08) && !(low & 0x08)) sel = (sel & ~0x01u) | 0x10;
            break;
        }
        return sel;
    }

    // --- requests
    // True once `sel` is what the phone has: answered, or taken as already so after some silence.
    bool ask(uint32_t now, unsigned sel) {
        if (sent_ != sel) { tries_ = 0; select(sel, now); return false; }
        if (settled_) return true;
        const int r = answer(result_);
        if (r == 1) { settled_ = confirmed_ = true; printf("[Phone] done\n"); return true; }
        if (now - sentMs_ < (uint32_t)(r ? kAgainMs : kAnswerMs)) return false;
        pthread_mutex_lock(&m_);
        const bool heard = heard_;
        pthread_mutex_unlock(&m_);
        if (++tries_ >= (heard ? kTries : kDeafTries)) {
            printf("[Phone] %s %d times: taken as already so\n", r ? "refused" : "no answer", tries_);
            settled_ = true;
            return true;
        }
        select(sel, now);
        return false;
    }
    void select(unsigned sel, uint32_t now) {
        sent_ = sel;
        sentMs_ = now;
        settled_ = confirmed_ = false;
        const bool ok = request(kSelect, sel, handle_, result_);
        printf("[Phone] in the car's Bluetooth settings the iPhone has Telephone %s, Audio %s now (selection %02X): %s\n",
               sel & kTelBits ? "on" : "off", sel & kAudioBit ? "on" : "off", sel, ok ? "sent" : "FAILED");
    }
    bool link(unsigned fkt, unsigned profile) { return request(fkt, profile, linkHandle_, linkResult_); }
    bool request(unsigned fkt, unsigned value, unsigned& handle, int& result) {
        most::Msg m;
        nextHandle_ = nextHandle_ >= 0xFFFF ? 0x0100 : nextHandle_ + 1;   // iDrive's own handles are small
        pthread_mutex_lock(&m_);
        handle = nextHandle_;
        result = 0;
        m.dst = (uint16_t)unit_;
        pthread_mutex_unlock(&m_);
        m.txType = 0; m.varTag = 1; m.varVal = 0; m.hdrTag = 0xFFFFu;
        m.src = 0; m.fblock = 0x54; m.inst = 0x00; m.fkt = (uint16_t)fkt; m.opType = most::kOpStartResultAck;
        const uint8_t d[9] = { (uint8_t)(nextHandle_ >> 8), (uint8_t)nextHandle_, addr_[0], addr_[1], addr_[2], addr_[3], addr_[4], addr_[5], (uint8_t)value };
        m.data.assign(d, d + 9);
        return most_->send(m);
    }
    int answer(const int& r) { pthread_mutex_lock(&m_); const int v = r; pthread_mutex_unlock(&m_); return v; }

    // --- files
    static bool put(const std::string& path, const std::string& text) {   // whole or not at all; the address is nobody else's business
        const std::string tmp = path + ".new";
        const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd < 0) return false;
        bool ok = write(fd, text.data(), text.size()) == (ssize_t)text.size() && fsync(fd) == 0;
        ok = close(fd) == 0 && ok && rename(tmp.c_str(), path.c_str()) == 0;
        if (!ok) unlink(tmp.c_str());
        return ok;
    }
    static std::string line(const uint8_t a[6], unsigned sel) {
        char t[32];
        snprintf(t, sizeof(t), "%02x:%02x:%02x:%02x:%02x:%02x %02x\n", a[0], a[1], a[2], a[3], a[4], a[5], sel);
        return t;
    }
    static void readChoices(const std::string& path, std::vector<Choice>& v) {
        FILE* f = fopen(path.c_str(), "r");
        if (!f) return;
        char t[64];
        while (v.size() < (size_t)kPhones && fgets(t, sizeof(t), f)) {
            unsigned b[7];
            if (sscanf(t, "%2x:%2x:%2x:%2x:%2x:%2x %2x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5], &b[6]) != 7 || !valid(b[6])) continue;
            Choice c;
            for (int i = 0; i < 6; ++i) c.addr[i] = (uint8_t)b[i];
            c.sel = b[6];
            v.push_back(c);
        }
        fclose(f);
    }
    void keep(bool on) {
        if (!on) { if (kept_) unlink(keptFile_.c_str()); kept_ = false; return; }
        kept_ = put(keptFile_, line(addr_, back_));
        if (kept_) {                                // the new name too, before anything is taken off
            struct timespec a, b;
            clock_gettime(CLOCK_MONOTONIC, &a);
            sync();
            clock_gettime(CLOCK_MONOTONIC, &b);
            const long ms = (long)(b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000;
            if (ms > 50) printf("[Phone] writing to the disk took %ld ms\n", ms);   // the main loop waited that long
        } else printf("[Phone] cannot write %s: after a power cut the driver has to tick them himself\n", keptFile_.c_str());
    }
    void remember(const uint8_t a[6], unsigned sel) {
        std::vector<Choice> v;
        readChoices(userFile_, v);
        if (!v.empty() && !memcmp(v[0].addr, a, 6) && v[0].sel == sel) return;   // no write to the flash
        std::string s = line(a, sel);
        int n = 1;
        for (size_t i = 0; i < v.size() && n < kPhones; ++i)
            if (memcmp(v[i].addr, a, 6)) { s += line(v[i].addr, v[i].sel); ++n; }
        put(userFile_, s);
    }
    void setMark(const char* what) {
        const std::string w = what ? std::string(what) + "\n" : "";
        if (w == marked_) return;
        marked_ = w;
        if (w.empty()) { unlink(mark_.c_str()); return; }
        const int fd = open(mark_.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);   // in RAM, where files cannot be renamed
        if (fd < 0) return;
        if (write(fd, w.data(), w.size()) != (ssize_t)w.size()) marked_.clear();
        close(fd);
    }

    // --- the MOST thread
    static bool unit(uint16_t a) { return a >= PhoneShow::kUnitLo && a <= PhoneShow::kUnitHi; }
    static void onRegistry(const std::vector<most::RegistryEntry>& reg, void* self) {
        PhoneLink* s = static_cast<PhoneLink*>(self);
        const most::RegistryEntry* bt = most::findRegistryEntry(reg, most::registryKey(0x54, 0x00));
        if (!bt || !unit(bt->address)) return;
        pthread_mutex_lock(&s->m_);
        s->unit_ = bt->address;
        pthread_mutex_unlock(&s->m_);
    }
    static void onUnit(const most::View& m, void* self) {
        PhoneLink* s = static_cast<PhoneLink*>(self);
        if (!s->most_ || !unit(m.src) || m.src == s->most_->selfAddress()) return;
        pthread_mutex_lock(&s->m_);
        if (m.op == most::kOpStatus || m.op == most::kOpResultAck) { s->unit_ = m.src; s->heard_ = true; }
        if (m.op == most::kOpStartResultAck && m.fkt == kSelect && m.len >= 9 && s->chosen_.size() < 16) {   // iDrive's own menu
            Choice c;
            memcpy(c.addr, m.data + 2, 6);
            c.sel = m.data[8];
            s->chosen_.push_back(c);
        }
        if (m.op == most::kOpStatus && m.fkt == kList && m.len >= 18) s->list_.assign(m.data, m.data + m.len);
        if (m.src == s->unit_ && m.len >= 2 && (m.op == most::kOpResultAck || m.op == most::kOpErrorAck || m.op == most::kOpError)) {
            const unsigned h = (unsigned)m.data[0] << 8 | m.data[1];
            const bool good = m.op == most::kOpResultAck;
            s->heard_ = true;
            if (m.fkt == kSelect && h == s->handle_) s->result_ = good ? 1 : -1;
            // 05: not there. For a disconnect that is as good.
            if ((m.fkt == kConnect || m.fkt == kDisconnect) && h == s->linkHandle_)
                s->linkResult_ = good && (m.len < 9 || !m.data[8] || (m.fkt == kDisconnect && m.data[8] == 0x05)) ? 1 : -1;
        }
        pthread_mutex_unlock(&s->m_);
    }

    most::Client* most_;
    std::string keptFile_, userFile_, phone_, mark_, marked_;
    // under m_: what the MOST thread hears
    pthread_mutex_t m_;
    unsigned unit_;
    bool heard_;
    unsigned handle_;                              // our last selection
    int result_;                                   // 1 done, -1 refused
    unsigned linkHandle_;                          // our last connect or disconnect
    int linkResult_;
    std::vector<Choice> chosen_;
    std::vector<uint8_t> list_;
    // the main thread
    unsigned nextHandle_;
    bool off_;                                     // something is off for addr_, or about to be; to be given back
    bool kept_, idle_;                             // idle_: the driver has nothing ticked, this session is left alone
    bool left_;                                    // off_ is from before our start
    uint8_t addr_[6];
    unsigned back_, sent_;
    bool settled_, confirmed_, offDone_;           // the last request is over; it was answered; the unit has taken something off
    int tries_;
    uint32_t sentMs_;
    bool over_;
    uint32_t overMs_;
    int drops_;
    uint32_t dropMs_;
    bool gone_;
    int ticks_, giving_;                           // giving_: the ticks are back, the links are being asked for
    uint32_t givingMs_;
    int rounds_;
    uint32_t roundMs_;
    bool waits_;
    uint32_t gaveMs_;
    bool gave_;
};

} // namespace car
} // namespace nbt
#endif

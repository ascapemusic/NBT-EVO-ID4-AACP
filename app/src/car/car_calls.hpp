// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
// The iPhone's calls in the instrument cluster while CarPlay has them, on the steering wheel's phone button. From the original
// NBT's wheel_calls.hpp (release 2.3), where it is car tested; not yet tried on this unit. Settings, "CarPlay calls in car".
// - phone button with no call on (on its release, as iDrive does it): the iPhone's recent calls, the newest first; without any
//   the favourites. Again: closed. Roller: moves; push: calls the one in focus. Only a push calls.
// - closed 5 s after the last action. iDrive may send its own list or close it for the same keys: ours goes out again after it.
// - the call itself: who rings with Accept / Reject, who is dialled, the running call with Hang up for 5 s and again at a turn
//   or push of the roller (which skips no song then), "Call ended" for 3 s.
// Nothing of it while a phone is the car's own telephone: iDrive shows all of that itself.
// The files are nbt-carplay's (src/carplay/cp_phone.h). Neither names nor numbers go into the log.
#ifndef CAR_CAR_CALLS_HPP
#define CAR_CAR_CALLS_HPP
#include "car/kombi_list.hpp"
#include "car/phone_show.hpp"
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>

namespace nbt {
namespace car {

class CarCalls {
public:
    enum { kOpenMs = 5000, kEndedMs = 3000, kPollMs = 200, kAfterHmiMs = 40, kAgainMs = 250, kRows = 12, kCopyMs = 40 };
    typedef void (*CallKey)(void* user);           // answers or ends the call, as the wheel's phone button does

    CarCalls() : most_(NULL), key_(NULL), user_(NULL), wake_(NULL), mode_(false), callSt_(0), open_(false), nq_(0), hmiNew_(false),
                 hmiMs_(0), kombi_(0x0101), down_(false), pushed_(false), released_(false), releasedMs_(0), lastRoll_(0x7F), kind_(kList),
                 focus_(0), id_(0x7F), timed_(false), untilMs_(0), sentMs_(0), again_(false), againMs_(0), polled_(false), pollMs_(0), asked_(0) {
        pthread_mutex_init(&m_, NULL);
    }

    // Before the client starts. ram: "/dev/shmem/nbt-carplay-", which goes with CarPlay; mark: a file in RAM that stays.
    bool attach(most::Client& c, const std::string& ram, const std::string& mark, CallKey key, void* user, volatile sig_atomic_t* wake = NULL) {
        ram_ = ram;
        key_ = key;
        user_ = user;
        wake_ = wake;
        if (!show_.attach(c, ram + "tel-phone", mark) || !c.addRoute(0xCA, most::kAny, most::kAny, most::kOpStatus, &onHmiList, this) ||
            !c.allowExact(0xCA, 0x00, kombi::kInfo, most::kOpStatus, 0x0101, 0x0108) ||
            !c.allowExact(0xCA, 0x00, kombi::kContent, most::kOpStatus, 0x0101, 0x0108) ||
            !c.allowExact(0xCA, 0x00, kombi::kPosition, most::kOpStatus, 0x0101, 0x0108) ||
            !c.allowExact(0xCA, 0x00, 0x001, most::kOpSet, PhoneShow::kUnitLo, PhoneShow::kUnitHi)) return false;
        most_ = &c;
        return true;
    }

    // MOST thread: a message of the wheel (block 15). True: the key is ours and nobody else's.
    bool wheel(int fkt, uint8_t v, uint32_t now) {
        if (!most_) return false;
        if (fkt == 0x400) {                        // the phone button; each message may come once per receiver
            if (v == 1) {
                if (!down_ && !(mode_ && !callSt_)) return false;
                down_ = true;
                return true;
            }
            if (down_) {
                down_ = false;
                released_ = true;
                releasedMs_ = now;
                put(kPhone);
                return true;
            }
            return released_ && now - releasedMs_ < (uint32_t)kCopyMs;
        }
        if (fkt != 0xC30 && fkt != 0xC31) return false;
        const uint8_t was = lastRoll_;
        if (fkt == 0xC30) lastRoll_ = v;
        if (fkt == 0xC31 && !v && pushed_) { pushed_ = false; return true; }   // the release after a push that was ours
        const int st = callSt_;
        if (!open_ && !(mode_ && (st == 4 || st == 5))) return false;
        if (fkt == 0xC31) { if (v == 1 && !pushed_) { pushed_ = true; put(kPush); } }
        else if (v != was && v == 0x80) put(kUp);
        else if (v != was && v == 0x7E) put(kDown);
        return true;
    }

    // Main loop. on: the setting; carplay: a CarPlay session with its own sound and calls runs.
    void service(uint32_t now, bool on, bool carplay) {
        if (!most_) return;
        if (on || show_.shown()) show_.service(now, on && carplay, !on);
        const int real = show_.real();
        mode_ = on && carplay && (real == 0 || (real < 0 && show_.shown()));
        if (most_->state() != most::kUp) { asked_ = 0; return; }
        int q[16], n;
        pthread_mutex_lock(&m_);
        n = nq_;
        memcpy(q, q_, sizeof(q));
        nq_ = 0;
        const bool hmiNew = hmiNew_;
        const uint32_t hmiMs = hmiMs_;
        pthread_mutex_unlock(&m_);
        if (!asked_ && mode_ && (asked_ = show_.hmi()) != 0) hmiNotify(asked_, true);
        if (asked_ && !on) { hmiNotify(asked_, false); asked_ = 0; }
        poll(now);
        if (!n && !open_) return;
        if (open_ && !mode_) { close("CarPlay is over"); return; }
        if (open_ && kind_ == kList && callSt_) { close("a call"); return; }
        for (int i = 0; i < n; ++i) act(q[i], now);
        if (!open_) return;
        if (timed_ && (int32_t)(now - untilMs_) >= 0) close("time");
        else if ((again_ && (int32_t)(now - againMs_) >= 0) || (hmiNew && now - hmiMs >= (uint32_t)kAfterHmiMs)) {
            again_ = false;
            send(now);
        }
    }
    // the main loop need not sleep its time out: a list is open
    bool busy() const { return open_; }

    void stop() {
        if (!most_ || most_->state() != most::kUp) return;
        if (open_) close("end");
        if (asked_) hmiNotify(asked_, false);
        asked_ = 0;
        show_.stop();
    }

private:
    enum Kind { kList, kRing, kDial, kCall, kEnded };
    enum Ev { kPhone, kUp, kDown, kPush };

    void put(int e) {
        pthread_mutex_lock(&m_);
        if (nq_ < 16) q_[nq_++] = e;
        pthread_mutex_unlock(&m_);
        if (wake_) *wake_ = 1;
    }
    static void onHmiList(const most::View& m, void* self) {   // iDrive's own lists to the cluster
        CarCalls* s = static_cast<CarCalls*>(self);
        if (!s->most_ || m.src < PhoneShow::kUnitLo || m.src > PhoneShow::kUnitHi || m.src == s->most_->selfAddress() ||
            (m.fkt != kombi::kInfo && m.fkt != kombi::kContent)) return;
        pthread_mutex_lock(&s->m_);
        if (m.dst >= 0x0101 && m.dst <= 0x0108) s->kombi_ = m.dst;
        s->hmiNew_ = true;
        s->hmiMs_ = m.rxMs;
        pthread_mutex_unlock(&s->m_);
        if (s->wake_ && s->open_) *s->wake_ = 1;
    }

    void out(uint16_t fkt, const std::vector<uint8_t>& d, unsigned tx) {
        most::Msg m;
        m.txType = tx; m.varTag = 1; m.varVal = 0; m.hdrTag = 0xFFFFu; m.src = 0;
        pthread_mutex_lock(&m_);
        m.dst = kombi_;
        pthread_mutex_unlock(&m_);
        m.fblock = 0xCA; m.inst = 0x00; m.fkt = fkt; m.opType = most::kOpStatus;
        m.data = d;
        most_->send(m);
    }
    void hmiNotify(unsigned hmi, bool set) {       // every property of iDrive's block CA, to us as well
        const unsigned me = most_->selfAddress();
        const uint8_t d[3] = { (uint8_t)(set ? 0x00 : 0x02), (uint8_t)(me >> 8), (uint8_t)me };
        most::Msg m;
        m.txType = 0; m.varTag = 1; m.varVal = 0; m.hdrTag = 0xFFFFu; m.src = 0;
        m.dst = (uint16_t)hmi; m.fblock = 0xCA; m.inst = 0x00; m.fkt = 0x001; m.opType = most::kOpSet;
        m.data.assign(d, d + 3);
        most_->send(m);
    }
    void newId() { id_ = id_ >= 0xFE || id_ < 0x80 ? 0x80 : (uint8_t)(id_ + 1); }
    unsigned signal() const {
        unsigned v = 0;
        if (FILE* f = fopen((ram_ + "tel-signal").c_str(), "r")) { if (fscanf(f, "%u", &v) != 1 || v > 5) v = 0; fclose(f); }
        return v;
    }
    void send(uint32_t now) {
        kombi::Info i = kind_ == kList ? kombi::phoneListInfo() : kombi::callInfo(kind_ == kRing ? 2 : kind_ == kEnded ? 1 : 3);
        i.phone = 1;
        i.signal = (uint16_t)signal();
        newId();
        pthread_mutex_lock(&m_);
        hmiNew_ = false;
        pthread_mutex_unlock(&m_);
        out(kombi::kContent, kombi::content(id_, rows_), 1);
        out(kombi::kPosition, kombi::position(id_, (unsigned)rows_.size(), 0, focus_), 0);
        out(kombi::kInfo, kombi::info(id_, i), 0);
        sentMs_ = now;
    }
    void opened(uint32_t now, uint32_t ms) {       // 0: until the call changes
        send(now);
        open_ = true;
        timed_ = ms != 0;
        untilMs_ = now + ms;
        again_ = true;
        againMs_ = now + kAgainMs;
    }
    void close(const char* why) {
        if (!open_) return;
        newId();
        out(kombi::kContent, kombi::content(id_, std::vector<kombi::Row>()), 1);
        out(kombi::kPosition, kombi::position(id_, 0, 0, 0), 0);
        out(kombi::kInfo, kombi::info(id_, kombi::closedInfo((uint16_t)signal())), 0);
        open_ = false;
        kind_ = kList;
        clear();
        printf("[Calls] list closed (%s)\n", why);
    }
    void clear() { rows_.clear(); what_.clear(); }
    void row(const std::string& text, bool pick, const std::string& what) {
        rows_.push_back(kombi::textRow(text, pick));
        what_.push_back(what);
    }

    bool load(const char* name) {
        char b[400];
        FILE* f = fopen((ram_ + name).c_str(), "r");
        if (!f) return false;
        while (rows_.size() < (size_t)kRows && fgets(b, sizeof(b), f)) {   // type TAB number TAB name
            b[strcspn(b, "\r\n")] = 0;
            char* number = strchr(b, '\t');
            char* who = number ? strchr(++number, '\t') : 0;
            if (!who) continue;
            *who++ = 0;
            if (*number || *who) row(*who ? who : number, true, number);
        }
        fclose(f);
        return !rows_.empty();
    }
    void openList(uint32_t now) {
        kind_ = kList;
        clear();
        focus_ = load("tel-recents") || load("tel-favourites") ? 1 : 0;
        if (!focus_) row("No recent calls", false, "");
        opened(now, kOpenMs);
        printf("[Calls] phone button: %u of the iPhone's calls in the cluster\n", focus_ ? (unsigned)rows_.size() : 0u);
    }
    // a number as the iPhone gave it: digits and what else a number may have, so nothing else gets into the command
    static bool numberOk(const std::string& n) {
        return !n.empty() && n.size() < 40 && n.find_first_not_of("0123456789+*#,;()-. ") == std::string::npos;
    }
    bool command(const std::string& text) {
        const std::string p = ram_ + "tel-cmd";
        unlink(p.c_str());                         // one never fetched
        const int fd = ::open(p.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd < 0) return false;
        const bool ok = ::write(fd, text.data(), text.size()) == (ssize_t)text.size();
        ::close(fd);
        return ok;
    }
    void openCall(Kind k, uint32_t now, const char* why) {
        const std::string who = !name_.empty() ? name_ : !number_.empty() ? number_ : std::string("Unknown number");
        kind_ = k;
        clear();
        row(who, false, "");
        focus_ = 0;
        if (k == kRing) { row("Accept", true, "accept"); row("Reject", true, "reject"); focus_ = 2; }
        else if (k == kDial) { row("Dialling number\xe2\x80\xa6", false, ""); row("Hang up", true, "hangup"); focus_ = 3; }
        else if (k == kEnded) row("Call ended", false, "");
        else {
            if (!name_.empty() && !number_.empty()) row(number_, false, "");
            row("Hang up", true, "hangup");
            focus_ = (unsigned)rows_.size();
        }
        opened(now, k == kRing || k == kDial ? 0 : k == kEnded ? (uint32_t)kEndedMs : (uint32_t)kOpenMs);
        printf("[Calls] in the cluster: %s\n", why);
    }
    void act(int e, uint32_t now) {
        if (e == kPhone) {
            if (open_) close("phone button");
            else if (mode_ && !callSt_) openList(now);
            return;
        }
        if (!open_) {                              // in the call, its list closed: shown again
            if (callSt_ == 4 || callSt_ == 5) openCall(kCall, now, "again");
            return;
        }
        if (timed_ && kind_ != kEnded) untilMs_ = now + kOpenMs;
        if (e != kPush) {
            const int by = e == kUp ? -1 : 1;
            for (int to = (int)focus_ + by; focus_ && to >= 1 && to <= (int)rows_.size(); to += by)
                if (!rows_[to - 1].tf1) {          // one that can be chosen
                    focus_ = (unsigned)to;
                    out(kombi::kPosition, kombi::position(id_, (unsigned)rows_.size(), 0, focus_), 0);
                    break;
                }
            return;
        }
        if (!focus_ || focus_ > what_.size()) return;
        const std::string w = what_[focus_ - 1];
        if (kind_ == kList) {
            if (!numberOk(w)) { close("that one has no number to call"); return; }
            const bool ok = command("dial " + w + "\n");
            printf("[Calls] row %u: the iPhone is asked to call it%s\n", focus_, ok ? "" : ": FAILED");
            close("calling");
            return;
        }
        if (w.empty()) return;
        printf("[Calls] in the cluster: %s\n", w.c_str());
        if (w == "reject" || (w == "hangup" && callSt_ == 5)) command("end\n");   // the key would take a held call up again
        else if (key_) key_(user_);
        close("done");
    }
    void poll(uint32_t now) {                      // nbt-carplay's file: "status direction", number, name
        if (polled_ && now - pollMs_ < (uint32_t)kPollMs) return;
        polled_ = true;
        pollMs_ = now;
        int st = 0, dir = 0;
        std::string number, name;
        if (mode_)
            if (FILE* f = fopen((ram_ + "tel-call").c_str(), "r")) {
                char b[200];
                if (!fgets(b, sizeof(b), f) || sscanf(b, "%d %d", &st, &dir) != 2) st = dir = 0;
                for (int i = 0; i < 2 && fgets(b, sizeof(b), f); ++i) { b[strcspn(b, "\r\n")] = 0; (i ? name : number) = b; }
                fclose(f);
            }
        if (st < 1 || st > 5) st = 0;
        const int was = callSt_;
        const bool text = st && (number != number_ || name != name_);
        if (st == was && !text) return;
        if (st) { number_ = number; name_ = name; }   // else: "Call ended" still names the caller
        callSt_ = st;
        if (st == 2) openCall(kRing, now, was == st ? "caller known" : "ringing");
        else if (st == 1 || (st == 3 && dir != 1)) openCall(kDial, now, was == st ? "callee known" : "dialling");
        else if (st) {
            const bool fresh = was < 3 || (was == 3 && kind_ == kDial);
            if (fresh || (text && open_ && kind_ == kCall)) openCall(kCall, now, fresh ? "the call is up" : "caller known");
        } else {
            if (mode_) openCall(kEnded, now, "call over");
            else close("CarPlay is over");
            number_.clear();
            name_.clear();
        }
    }

    most::Client* most_;
    std::string ram_;
    CallKey key_;
    void* user_;
    volatile sig_atomic_t* wake_;
    PhoneShow show_;
    volatile bool mode_;                           // main thread writes: the cluster's lists are ours
    volatile int callSt_;                          // main thread writes: 1 sending, 2 ringing, 3 connecting, 4 active, 5 held; 0 none
    volatile bool open_;                           // main thread writes
    pthread_mutex_t m_;
    int q_[16], nq_;                               // under m_, with the next three
    bool hmiNew_;                                  // iDrive sent the cluster a list since we did
    uint32_t hmiMs_;
    uint16_t kombi_;
    bool down_, pushed_, released_;                // MOST thread
    uint32_t releasedMs_;
    uint8_t lastRoll_;
    Kind kind_;                                    // main thread, with the rest
    std::string number_, name_;
    std::vector<kombi::Row> rows_;
    std::vector<std::string> what_;                // one per row: the number to call, or "accept", "reject", "hangup"
    unsigned focus_;
    uint8_t id_;
    bool timed_;
    uint32_t untilMs_, sentMs_;
    bool again_;
    uint32_t againMs_;
    bool polled_;
    uint32_t pollMs_;
    unsigned asked_;                               // iDrive's address, its block CA asked for messages
};

} // namespace car
} // namespace nbt
#endif

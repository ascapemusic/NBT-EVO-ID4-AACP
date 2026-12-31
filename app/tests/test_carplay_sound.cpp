// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: carplay_sound.hpp with the real MOST client on the fake DsiClient: the exact requests to the ConnectionMaster,
// its answers, refusals and silence, the connection table, another source chosen in iDrive, a killed run's connection.
#undef NDEBUG
#include "carplay_sound.hpp"
#include "most_fixture.hpp"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace nbt;
using namespace nbt::most;

static const uint16_t kMaster = 0x100E, kMe = 0x205D;
static std::vector<int> g_told;
static void told(CarplaySound::Answer a, void*) { g_told.push_back(a); }
static bool one(int a) { const bool ok = g_told.size() == 1 && g_told[0] == a; g_told.clear(); return ok; }
static std::string g_record;
static bool recorded() { return access(g_record.c_str(), F_OK) == 0; }

static void registry(uint16_t address) {
    std::vector<uint8_t> p;
    putLe32(p, address ? 2 : 1);
    putLe16(p, 0x2021); putLe16(p, 0x5200);
    if (address) { putLe16(p, address); putLe16(p, 0x0300); }
    fake_dsi::data(kAttrRegistry, &p[0], (uint32_t)p.size());
}
static void from03(uint16_t fkt, uint8_t op, const std::vector<uint8_t>& d, uint16_t dst = kMe) {
    Msg m;
    m.txType = 1; m.varTag = 2; m.varVal = 0; m.dst = dst; m.src = kMaster;
    m.fblock = 3; m.inst = 0; m.fkt = fkt; m.opType = op; m.hdrTag = 33; m.data = d;
    const std::vector<uint8_t> f = buildMessage(m);
    fake_dsi::data(kInfoMessage, &f[0], (uint32_t)f.size());
}
// every request since the last call: function, connection; the handle of the newest in g_handle
static uint16_t g_handle;
static size_t g_at;
static std::vector<int> asked() {
    std::vector<int> r;
    const std::vector<fake_dsi::Call> c = fake_dsi::snapshot();
    for (; g_at < c.size(); ++g_at) {
        if (c[g_at].kind != fake_dsi::Call::kRequest || c[g_at].id != kReqProcessMessage) continue;
        Msg m;
        assert(parseMessage(&c[g_at].payload[4], c[g_at].payload.size() - 4, m));
        assert(m.dst == kMaster && m.src == kMe && m.fblock == 3 && m.inst == 0 && m.opType == kOpStartResultAck && m.data.size() == 4);
        assert(m.data[2] == 0 && m.data[3] == 0xb8);
        g_handle = (uint16_t)(m.data[0] << 8 | m.data[1]);
        assert(g_handle >= 0x0100);
        r.push_back(m.fkt);
    }
    return r;
}
static bool only(int fkt) { const std::vector<int> a = asked(); return a.size() == 1 && a[0] == fkt; }
static std::vector<uint8_t> handle(int extra = -1) {
    std::vector<uint8_t> d;
    d.push_back((uint8_t)(g_handle >> 8)); d.push_back((uint8_t)g_handle);
    if (extra >= 0) d.push_back((uint8_t)extra);
    return d;
}
static void table(const char* hex) {
    std::vector<uint8_t> d(2, 0);
    for (; *hex; hex += 2) { char b[3] = { hex[0], hex[1], 0 }; d.push_back((uint8_t)strtoul(b, NULL, 16)); }
    from03(0xC03, kOpStatus, d);
}

struct Rig {
    Client c;
    CarplaySound s;
    Rig(uint16_t address = kMaster) {
        fake_dsi::reset();
        g_at = 0; g_told.clear();
        assert(s.attach(c, g_record.c_str(), &told, NULL));
        most_fixture::startClient(c);
        registry(address);
        asked();
    }
    void build(uint32_t t) {
        s.want(true);
        s.service(t);
        assert(only(0x053) && recorded() && g_told.empty() && !s.built() && s.ours());   // the car's volume comes before its answer
        from03(0x053, kOpResultAck, handle());
        s.service(t + 100);
        assert(one(CarplaySound::kOn) && s.built() && s.ours());
    }
};

int main() {
    char dir[] = "/tmp/carsoundXXXXXX";
    assert(mkdtemp(dir));
    g_record = std::string(dir) + "/r";
    {   // there and back
        Rig r;
        r.s.service(1000);
        assert(asked().empty());
        r.build(1000);
        r.s.service(5000);
        assert(asked().empty() && g_told.empty());
        r.s.want(false);
        r.s.service(5100);
        assert(only(0x054) && recorded());
        from03(0x054, kOpResultAck, handle());
        r.s.service(5200);
        assert(!recorded() && g_told.empty() && asked().empty());
    }
    {   // somebody else's answers do not count; the table is an answer too
        Rig r;
        r.s.want(true);
        r.s.service(1000);
        assert(only(0x053));
        std::vector<uint8_t> other(2, 0xb1);
        from03(0x053, kOpResultAck, other);
        from03(0x053, kOpErrorAck, other);
        from03(0x053, kOpError, std::vector<uint8_t>(1, 0x42), 0x2099);
        r.s.service(1100);
        assert(g_told.empty());
        table("00010000b804");             // asked for, not heard yet
        r.s.service(1200);
        assert(g_told.empty());
        table("00010400b800");
        r.s.service(1300);
        assert(one(CarplaySound::kOn));
        unlink(g_record.c_str());
    }
    {   // refused, then silence: taken back both times, and only told once
        Rig r;
        r.s.want(true);
        r.s.service(1000);
        assert(only(0x053));
        from03(0x053, kOpErrorAck, handle(0x42));
        r.s.service(1100);
        assert(one(CarplaySound::kFailed) && only(0x054));
        from03(0x054, kOpErrorAck, handle(0x42));
        r.s.service(1200);
        assert(only(0x054));
        from03(0x054, kOpResultAck, handle());
        r.s.service(1300);
        assert(!recorded());
        r.s.want(true);
        r.s.service(2000);
        assert(only(0x053));
        r.s.service(3900);
        assert(g_told.empty());
        r.s.service(4000);
        assert(one(CarplaySound::kFailed) && only(0x054));
        for (uint32_t t = 6000; t < 14000; t += 2000) r.s.service(t);
        assert(asked().size() == 2 && recorded());   // three tries in all; the record stays
    }
    {   // the next start takes it back
        assert(recorded());
        Rig r;
        r.s.service(1000);
        assert(only(0x054));
        from03(0x054, kOpResultAck, handle());
        r.s.service(1100);
        assert(!recorded());
    }
    {   // another source chosen; the phone's Bluetooth music going is not that
        Rig r;
        r.build(1000);
        table("00c70400b800");
        r.s.service(3000);
        table("00010400b800");
        r.s.service(3300);
        assert(g_told.empty());
        table("00240400b800");
        r.s.service(3600);
        assert(one(CarplaySound::kLeft) && r.s.built());
        r.s.service(3900);
        assert(g_told.empty() && asked().empty());
        table("002400");                             // the car took ours away
        r.s.service(4000);
        assert(one(CarplaySound::kOff) && !r.s.built() && !r.s.ours() && !recorded());
    }
    {   // a change right after the build is the build's own
        Rig r;
        r.build(1000);
        table("00010400b800");
        r.s.service(1500);
        table("00240400b800");
        r.s.service(2000);
        r.s.service(4000);
        assert(g_told.empty());
        r.s.release();
        assert(only(0x054));
        unlink(g_record.c_str());
    }
    {   // no ConnectionMaster in the car: "off" at first, as it may only be late, and nbt-carplay asks again; then refused
        Rig r(0);
        for (uint32_t t = 1000; t < 1000 + CarplaySound::kMissingMs; t += 1000) {
            r.s.want(true);
            r.s.service(t);
            assert(one(CarplaySound::kOff) && asked().empty() && !recorded());
        }
        r.s.want(true);
        r.s.service(1000 + CarplaySound::kMissingMs);
        assert(one(CarplaySound::kFailed) && asked().empty() && !recorded());
    }
    {   // it is there some seconds after nbt-aad's start: the sound comes. Gone in between, the time starts anew
        Rig r(0);
        r.s.want(true);
        r.s.service(1000);
        assert(one(CarplaySound::kOff));
        registry(kMaster);
        r.s.service(15000);
        registry(0);
        r.s.want(true);
        r.s.service(30000);
        assert(one(CarplaySound::kOff));
        registry(kMaster);
        asked();
        r.build(31000);
        r.s.release();
        unlink(g_record.c_str());
    }
    {   // wanted no more before the car answered
        Rig r;
        r.s.want(true);
        r.s.service(1000);
        assert(only(0x053));
        r.s.want(false);
        from03(0x053, kOpResultAck, handle());
        r.s.service(1100);
        g_told.clear();
        r.s.service(1200);
        assert(only(0x054));
        unlink(g_record.c_str());
    }
    {   // given back and wanted again before service() looked: still built, and nbt-carplay gets its answer, once
        Rig r;
        r.build(1000);
        r.s.want(false);
        r.s.want(true);
        r.s.service(5000);
        assert(one(CarplaySound::kOn) && asked().empty() && r.s.built());
        r.s.service(5025);
        r.s.service(9000);
        assert(g_told.empty() && asked().empty());
        r.s.want(false);                            // and the way back works as ever
        r.s.service(9100);
        assert(only(0x054));
        from03(0x054, kOpResultAck, handle());
        r.s.service(9200);
        assert(!recorded() && g_told.empty());
    }
    {   // the client's exception is for these two functions alone
        Rig r;
        Msg m = connmaster::connectionRequest(true, kMaster, 0, 0x4A00, 0xB8);
        assert(r.c.send(m));
        m.fkt = 0x055;
        assert(!r.c.send(m));
        m.fkt = 0x053; m.opType = kOpSet;
        assert(!r.c.send(m));
        m.opType = kOpStartResultAck; m.fblock = 0x82;
        assert(!r.c.send(m));
        assert(!r.c.allowHeadUnit(0x04, 1, 2));
    }
    rmdir(dir);
    printf("[PASS] test_carplay_sound\n");
    return 0;
}

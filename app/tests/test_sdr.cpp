// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for sdr_builder: what the phone is told about the car, read back from the bytes that go to it.
#include "car_config.hpp"
#include "sdr_builder.hpp"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace nbt;
typedef std::vector<uint8_t> Bytes;

static uint64_t varint(const Bytes& p, size_t& i) {
    uint64_t v = 0;
    for (int sh = 0;; sh += 7) {
        assert(i < p.size() && sh < 64);
        const uint8_t b = p[i++];
        v |= (uint64_t)(b & 0x7F) << sh;
        if (!(b & 0x80)) return v;
    }
}

struct Field { unsigned id; bool isMessage; uint64_t value; Bytes body; };

static std::vector<Field> fields(const Bytes& p) {
    std::vector<Field> out;
    for (size_t i = 0; i < p.size();) {
        const uint64_t key = varint(p, i);
        Field f = Field();
        f.id = (unsigned)(key >> 3);
        f.isMessage = (key & 7) == 2;
        assert(f.isMessage || (key & 7) == 0);
        f.value = varint(p, i);
        if (f.isMessage) {
            assert(f.value <= p.size() - i);
            f.body.assign(p.begin() + i, p.begin() + i + (size_t)f.value);
            i += (size_t)f.value;
        }
        out.push_back(f);
    }
    return out;
}

static Bytes sub(const Bytes& p, unsigned id, size_t nth = 0) {
    const std::vector<Field> f = fields(p);
    for (size_t i = 0; i < f.size(); ++i) if (f[i].id == id && f[i].isMessage && nth-- == 0) return f[i].body;
    assert(!"no such field");
    return Bytes();
}
static int num(const Bytes& p, unsigned id) {
    const std::vector<Field> f = fields(p);
    for (size_t i = 0; i < f.size(); ++i) if (f[i].id == id && !f[i].isMessage) return (int)f[i].value;
    return -1;
}
static std::string text(const Bytes& p, unsigned id) { const Bytes b = sub(p, id); return std::string(b.begin(), b.end()); }

static Bytes session(const char* bt = "") {
    SdrIdentity id;
    id.btAdapterAddress = bt;
    return serializeManifest(sessionManifest(id));
}
static std::vector<int> channels(const Bytes& m) {
    std::vector<int> ids;
    const std::vector<Field> f = fields(m);
    for (size_t i = 0; i < f.size(); ++i) if (f[i].id == 1) ids.push_back(num(f[i].body, 1));
    return ids;
}
static Bytes channel(const Bytes& m, int id) {
    const std::vector<Field> f = fields(m);
    for (size_t i = 0; i < f.size(); ++i) if (f[i].id == 1 && num(f[i].body, 1) == id) return f[i].body;
    assert(!"no such channel");
    return Bytes();
}
static size_t differences(const Bytes& a, const Bytes& b) {
    assert(a.size() == b.size());
    size_t n = 0;
    for (size_t i = 0; i < a.size(); ++i) n += a[i] != b[i];
    return n;
}

static void testChannels() {
    const Bytes m = session();
    const std::vector<int> ids = channels(m);
    const int want[] = { AA_CH_SENSORS, AA_CH_CLUSTER_VIDEO, AA_CH_CLUSTER_INPUT, AA_CH_AUX_VIDEO, AA_CH_AUX_INPUT, AA_CH_MAIN_VIDEO,
                         AA_CH_MAIN_INPUT, AA_CH_GUIDANCE_AUDIO, AA_CH_NAV_STATUS, AA_CH_PHONE_STATUS, AA_CH_MEDIA_PLAYBACK,
                         AA_CH_VENDOR_EXTENSION, AA_CH_MICROPHONE };
    assert(ids == std::vector<int>(want, want + sizeof(want) / sizeof(want[0])));
    // Music comes over Bluetooth: the one sound channel is SYSTEM_AUDIO, 16 and 48 kHz, one channel, PCM.
    const Bytes sound = sub(channel(m, AA_CH_GUIDANCE_AUDIO), 3);
    assert(num(sound, 1) == CODEC_AUDIO_PCM && num(sound, 2) == AUDIO_TYPE_SYSTEM);
    assert(num(sub(sound, 3, 0), 1) == 16000 && num(sub(sound, 3, 1), 1) == 48000);
    assert(num(sub(sound, 3, 1), 2) == 16 && num(sub(sound, 3, 1), 3) == 1);
    assert(num(sub(sub(channel(m, AA_CH_MICROPHONE), 5), 2), 1) == 16000);
    // The sensors, in the order the phone's own test head unit lists them.
    const std::vector<Field> s = fields(sub(channel(m, AA_CH_SENSORS), 2));
    const int sensors[] = { 1, 2, 3, 5, 6, 7, 8, 10, 13, 19, 21 };
    const size_t n = sizeof(sensors) / sizeof(sensors[0]);
    assert(s.size() == n + 2);
    for (size_t i = 0; i < n; ++i) assert(s[i].id == 1 && num(s[i].body, 1) == sensors[i]);
    printf("channels OK (%u bytes)\n", (unsigned)m.size());
}

// The car's Bluetooth address makes one more channel, the last field of the message.
static void testBluetooth() {
    const Bytes plain = session(), with = session("AA:BB:CC:DD:EE:FF");
    assert(with.size() > plain.size() && memcmp(&with[0], &plain[0], plain.size()) == 0);
    assert(channels(with).back() == AA_CH_BLUETOOTH);
    assert(text(sub(channel(with, AA_CH_BLUETOOTH), 6), 1) == "AA:BB:CC:DD:EE:FF");
}

// 1280 x 720, of which the panel shows the top 480 rows: the phone keeps its controls there.
static void testPicture() {
    const struct { const char* env; int dpi; } kSizes[] = {
        { NULL, 140 }, { "", 140 }, { "110", 110 }, { "150", 150 }, { "0", 140 }, { "-5", 140 }, { "x", 140 }
    };
    for (size_t i = 0; i < sizeof(kSizes) / sizeof(kSizes[0]); ++i) {
        if (kSizes[i].env) setenv("NBT_VID_DPI", kSizes[i].env, 1); else unsetenv("NBT_VID_DPI");
        const Bytes m = session();
        const Bytes v = sub(sub(channel(m, AA_CH_MAIN_VIDEO), 3), 4);
        assert(num(v, 1) == VIDEO_1280X720 && num(v, 2) == VIDEO_FPS_30 && num(v, 10) == CODEC_VIDEO_H264);
        assert(num(v, 5) == kSizes[i].dpi && num(v, 9) == kSizes[i].dpi);
        const Bytes insets = sub(sub(v, 11), 1);
        assert(num(insets, 1) == 0 && num(insets, 2) == 240 && num(insets, 3) == 0 && num(insets, 4) == 0);
        const Bytes touch = sub(sub(channel(m, AA_CH_MAIN_INPUT), 4), 2);
        assert(num(touch, 1) == 1280 && num(touch, 2) == 720);
    }
    unsetenv("NBT_VID_DPI");
    // "MINI screen": the phone also keeps 40 px off the left and right edge
    const struct { const char* env; int side; } kMini[] = { { "1", 40 }, { "0", 0 }, { "", 0 }, { "10", 0 } };
    for (size_t i = 0; i < sizeof(kMini) / sizeof(kMini[0]); ++i) {
        setenv("NBT_MINI", kMini[i].env, 1);
        const Bytes v = sub(sub(channel(session(), AA_CH_MAIN_VIDEO), 3), 4), insets = sub(sub(v, 11), 1);
        assert(num(v, 1) == VIDEO_1280X720 && num(insets, 1) == 0 && num(insets, 2) == 240);
        assert(num(insets, 3) == kMini[i].side && num(insets, 4) == kMini[i].side);
    }
    unsetenv("NBT_MINI");
}

static void testDriverSide() {
    unsetenv("NBT_DRIVER_SIDE");
    const Bytes left = session();
    assert(num(left, 6) == DRIVER_POSITION_LEFT);
    const char* const kLeft[] = { "", "left", "RHD", "Right", "right ", "1" };
    for (size_t i = 0; i < sizeof(kLeft) / sizeof(kLeft[0]); ++i) {
        setenv("NBT_DRIVER_SIDE", kLeft[i], 1);
        assert(session() == left);
    }
    setenv("NBT_DRIVER_SIDE", "right", 1);
    const Bytes right = session();
    assert(num(right, 6) == DRIVER_POSITION_RIGHT && differences(left, right) == 1);
    unsetenv("NBT_DRIVER_SIDE");
}

// The make is on the phone's exit icon, and each make has a vehicle id of its own, the same every time.
static void testMake() {
    const struct { const char* env; const char* name; } kMakes[] = {
        { NULL, "BMW" }, { "bmw", "BMW" }, { "mini", "MINI" }, { "rollsroyce", "Rolls-Royce" }, { "audi", "BMW" }
    };
    std::string ids[5];
    for (size_t i = 0; i < 5; ++i) {
        if (kMakes[i].env) setenv("NBT_VEHICLE", kMakes[i].env, 1); else unsetenv("NBT_VEHICLE");
        const Bytes m = session();
        assert(text(m, 2) == kMakes[i].name && text(m, 7) == kMakes[i].name);
        const Bytes info = sub(m, 17);                // the same names once more
        assert(text(info, 1) == kMakes[i].name && text(info, 4) == text(m, 5));
        ids[i] = text(m, 5);
        assert(ids[i].size() == 36);
    }
    assert(ids[0] == ids[1] && ids[0] == ids[4] && ids[0] != ids[2] && ids[0] != ids[3] && ids[2] != ids[3]);
    unsetenv("NBT_VEHICLE");
}

int main() {
    unsetenv("NBT_VEHICLE");
    testChannels();
    testBluetooth();
    testPicture();
    testDriverSide();
    testMake();
    printf("test_sdr OK\n");
    return 0;
}

// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The car's microphone for the Google Assistant and voice search over Android Auto.
//
// The phone opens the microphone over the Android Auto connection (channel 14); AASession answers and sends what
// postMicData gets. While it is open a thread captures from the car's audio manager through its A2I client library
// (liba2i_client, loaded when it is needed): input /output_multich_0, 22050 Hz, 4 channels, 16 bits, the one CarPlay's
// calls use too (carplay/cp_mic.c). The phone gets 16 kHz mono in pieces of 16 ms: channels 0 and 1 averaged, made as loud
// as speech should be (MicGain). When nothing comes, the car's own phone or voice program has the microphone: opened again.
// Calls are not affected: they go over the car's own Bluetooth.
//
//   NBT_MIC=0            off: the phone's request is still answered, it just hears nothing (the phone's own voice button works)
//   NBT_MIC_GAIN=n       a fixed amplification 1..32 instead of the automatic one
//   NBT_MIC_ENDPOINT, NBT_MIC_RATE, NBT_MIC_CHANNELS    another input and its format
#ifndef AA_MIC_HPP
#define AA_MIC_HPP

#include <stddef.h>
#include <stdint.h>

namespace nbt {
class AASession;

// The amplification: from the loudest sample of each piece it learns how loud the driver speaks, and brings that to about a
// third of full scale. Up slowly and only on speech, down at once, never above kMax, so that a silent cabin does not turn
// into noise. The last word is a limiter: nothing is cut off hard. Pure: tests/test_aa_mic.cpp.
class MicGain {
public:
    enum { kStart = 4, kMin = 1, kMax = 16, kTarget = 11000, kSpeech = 120 };
    explicit MicGain(int fixed = 0) : fixed_(fixed), gain_(fixed ? (float)fixed : (float)kStart) {}
    // The factor for a piece whose loudest sample is peak.
    float next(int peak) {
        if (fixed_) return gain_;
        const float want = peak > 0 ? (float)kTarget / (float)peak : (float)kMax;
        if (want < gain_) gain_ = want;                                             // too loud: at once
        else if (peak >= kSpeech) gain_ += (want - gain_) * 0.02f;                  // about 0.6 s
        if (gain_ > (float)kMax) gain_ = (float)kMax;
        if (gain_ < (float)kMin) gain_ = (float)kMin;
        return gain_;
    }
    float gain() const { return gain_; }
private:
    int fixed_;
    float gain_;
};

// Any rate and number of channels to 16 kHz mono: channels 0 and 1 averaged, straight lines between the samples.
class MicResampler {
public:
    enum { kOutRate = 16000 };
    MicResampler(unsigned rate, unsigned channels) : rate_(rate), channels_(channels), pos_(0), prev_(0) {}
    // Returns how many samples it wrote to out (room for frames * 16000 / rate + 1).
    size_t run(const int16_t* in, size_t frames, int16_t* out) {
        size_t n = 0;
        for (size_t f = 0; f < frames; ++f, in += channels_) {
            const int cur = channels_ > 1 ? (in[0] + in[1]) / 2 : in[0];
            while (pos_ < kOutRate) {
                out[n++] = (int16_t)(prev_ + (int)((long long)(cur - prev_) * (long long)pos_ / kOutRate));
                pos_ += rate_;
            }
            pos_ -= kOutRate;
            prev_ = cur;
        }
        return n;
    }
private:
    unsigned rate_, channels_, pos_;
    int prev_;
};

namespace mic {
// Loads the library, starts the thread and takes the session's microphone requests. False: off, or not on this unit.
bool start(AASession& session);
// Ends a running capture and the thread, before the session is stopped. Safe when start() was not called or failed.
void stop();
} // namespace mic

} // namespace nbt

#endif

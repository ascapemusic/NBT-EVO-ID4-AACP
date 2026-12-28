// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_VIDEO_DCE_PLAYER_HPP
#define NBT_VIDEO_DCE_PLAYER_HPP

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

namespace nbt {

// H.264 to the panel without mm-renderer, for head units that have none (iDrive 4): the hardware decoder writes into the
// buffers of an NV12 window on the video pipeline. Recipe and numbers: docs/how-it-works.md, tried out with
// tools/dce_bench.
//
// The window is invisible until LayerManager shows the surface named by `windowId`. While it exists it holds the video
// pipeline that BMW's reversing camera also asks for, so it must be closed whenever Android Auto is not on screen.
//
// open(), close() and decode() must not overlap: VideoManager stops its worker before close(). The co-processor can
// stop answering and then none of its calls return; open() and close() end the process in that case.
class DcePlayer {
public:
    enum Result { kOk, kDamaged, kFailed };   // kFailed: only close() and open() help

    DcePlayer();
    ~DcePlayer() { close(); }

    static bool available();   // the unit has the decoder libraries
    bool open(int width, int height, int panelW, int panelH, const char* windowId);
    void close();
    bool isOpen() const { return open_; }

    // One access unit in Annex B form, with the stored SPS/PPS in front when `configLen` is not 0. Worker thread.
    Result decode(const uint8_t* config, size_t configLen, const uint8_t* data, size_t len);

    // The picture on the screen, for a reader in any thread: w x h luma at `y`, NV12 chroma (w x h/2) at `uv`; w a multiple
    // of 8, both aligned to 8. The memory is uncached: tens of ms. It never holds up decode(): false when there is no
    // picture or the decoder has taken the buffer back meanwhile.
    bool copyPicture(uint8_t* y, uint8_t* uv, int w, int h);

    uint32_t pictures() const { return shown_; }   // posted to the window since open()
    uint32_t busyMs() const;                       // how long the current decode() has been running, 0 when none

private:
    enum { kBufs = 6 };   // window buffers; the panel keeps up to two, the decoder its references
    struct Hw;

    bool newDecoder(int width, int height);
    bool openDecoder(int width, int height);
    void drain();
    void closeWindow();
    bool openWindow(int panelW, int panelH, const char* windowId);
    int freeBuffer();
    void logStats(bool last);

    Hw* hw_;
    pthread_mutex_t copy_;       // held while a picture is copied: close() waits for it
    volatile uint32_t used_[kBufs];   // how often each buffer was given to the decoder
    volatile bool open_;
    volatile uint32_t shown_, startedMs_;
    int bufW_, bufH_;
    size_t inputMax_;
    bool held_[kBufs];
    volatile int onScreen_; int before_;      // the last buffer posted, and the one before it, which the panel may still read
    uint32_t postedMs_, statsMs_, decoded_, errors_, decodeSum_, decodeMax_, postSum_, postMax_;
};

} // namespace nbt
#endif

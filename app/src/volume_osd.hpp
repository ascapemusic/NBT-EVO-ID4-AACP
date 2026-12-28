// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_VOLUME_OSD_HPP
#define NBT_VOLUME_OSD_HPP

// Volume bar over the phone's picture: a QNX Screen window of its own (RGBA8888, per-pixel alpha) on LayerManager surface
// 1281, drawn like iDrive's own bar (aa_volume_bar.hpp). It appears when the volume changes and clears itself 1.4 s later.
//
// Its window is named "1281", so LayerManagerService gives it a surface of its own. VideoManager puts that surface on top
// of the picture's while the picture is shown; the layer's hide order holds neither, so the bar leaves with the picture. A
// failure only means "no bar" - the daemon keeps running. On by default, NBT_VOL_OSD=0 turns it off; the value comes from
// the car's own volume (AudioMaster 0x20/0x0C08).

#include <stdint.h>

namespace nbt {

class VolumeOsd {
public:
    VolumeOsd();
    ~VolumeOsd();

    // LayerManager surface of the bar: its window's id string. A window whose id string is a number gets that
    // surface from LayerManagerService on its first post (created if missing, window bound as native content).
    static const int kSurfaceId = 1281;

    // Spawns the drawing thread, which creates a top-level window of the panel's size in a context of its own. Returns
    // false (and does nothing) when Screen cannot provide a window.
    bool start(int panelW, int panelH);
    void stop();

    // Thread-safe: records the level (0..100), repaints and re-arms the hide timer.
    void setLevel(int pct);

    // Thread-safe: follow the picture's own show/hide (reverse, park assist, BACK hold, ...). The surface itself leaves
    // with the picture (VideoManager's render order); hidden here only means no bar is drawn (iDrive shows its own) and a
    // bar on screen is cleared, so it is not still there when the picture comes back.
    void setShown(bool shown);

    // Which projection the bar names: Apple CarPlay (true) or Android Auto. Any time, before setLevel().
    void setCarplay(bool on);

    // True once LayerManager has surface 1281 for this window and it is set up (panel-sized source and destination,
    // visibility 1). Only then may VideoManager put it in the picture's layer's render order.
    bool surfaceReady() const { return surfaceReady_; }

    // True when the window was created (the bar can then be expected to appear).
    bool ready() const { return ready_; }

private:
    static void* threadThunk(void* self);
    void loop();

    int panelW_, panelH_;
    volatile bool running_;
    volatile bool ready_;
    volatile int level_;        // 0..100
    volatile bool dirty_;
    volatile bool shown_;          // the picture is on screen (setShown)
    volatile bool carplay_;        // setCarplay
    volatile bool surfaceReady_;   // LayerManager surface 1281 exists for the window and is set up
};

} // namespace nbt

#endif // NBT_VOLUME_OSD_HPP

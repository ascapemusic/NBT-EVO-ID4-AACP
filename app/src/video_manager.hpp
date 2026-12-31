// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef VIDEO_MANAGER_HPP
#define VIDEO_MANAGER_HPP

#include "frame_queue.hpp"
#include "video/dce_player.hpp"
#include "video/layer_client.hpp"
#include "video/rebuild_hold.hpp"
#include "video/frame_pace.h"
#include <stdint.h>
#include <stddef.h>
#include <pthread.h>
#include <vector>

namespace nbt {

// The phone's picture: a queue, a worker thread, the hardware decoder (video/dce_player.hpp) and the surface in iDrive's
// layer. Decoder and window exist only while the picture may be on screen: BMW's reversing camera needs the same video
// pipeline.
class VideoManager {
public:
    // LayerManagerService makes a surface for any window whose id string is an unused number, on that window's first post.
    // 256 is iDrive's, 1281 the volume bar's (volume_osd.hpp).
    static const int kSurface = 1282;
    static const char* const kWindowId;   // the same number as a string

    VideoManager();
    ~VideoManager();

    bool init(int panelW, int panelH);    // false: this unit has no decoder library
    void stop();

    void setVisible(bool visible);        // main thread

    // Call from the AASession end-of-session callback: drops queued frames and the cached SPS/PPS of
    // the finished session and makes the decoder re-sync. Does not touch the screen (setVisible()).
    void endSession();

    bool prepareForSession();             // builds the decoder, unless the screen is blocked
    // CarPlay sends the panel's 480 rows, Android Auto a 720 row canvas (0). Takes effect with the next
    // prepareForSession().
    void setStreamHeight(int rows);
    // The decoder is about to be built again (back from iDrive): keep the phone's pictures from its next
    // keyframe on until it exists (video/rebuild_hold.hpp), so the phone can be asked for them before the build.
    void holdFramesForRebuild();
    void parkDecoder();                   // closes decoder and window; prepareForSession() builds new ones
    bool decoderParked();
    // Any thread: the picture on the screen (DcePlayer::copyPicture).
    bool copyPicture(uint8_t* y, uint8_t* uv, int w, int h) { return player_.copyPicture(y, uv, w, h); }
    // Main thread: while blocked no decoder and no window exist, so BMW's camera finds the video pipeline
    // free. A session that starts meanwhile gets its decoder when the block ends (decoderParked()).
    void setScreenBlocked(bool blocked);
    // Main thread: the picture is wanted and the decoder runs, but the surface is not shown yet. Then
    // service() shows it with the first picture: called every 10 ms, not only on the 250 ms tick.
    bool showPending() const { return visible_ && !own_shown_ && player_.isOpen(); }
    void service();                       // main loop, every tick
    // Main thread: the picture is in iDrive's layer.
    bool onScreen() const { return own_shown_; }
    // Main thread: the decoder failed too often: no picture any more until the next session.
    bool gaveUp() const { return own_failures_ >= 5 && !player_.isOpen(); }
    // After a parked decoder is rebuilt the phone is mid-stream: P-frames without their reference decode as grey,
    // jittery, wrong-colour garbage. Frames are dropped until the first IDR. releaseKeyframeWait()
    // gives up waiting (the phone never sent one).
    bool waitingForKeyframe();
    void releaseKeyframeWait();
    // A frame was lost on the way to the decoder (queue full, or the decoder did not take it) and no keyframe has been
    // queued since: the picture stays damaged until one comes. The main loop asks the phone for it (keyframe_ask.hpp).
    bool keyframeWanted();
    void clearKeyframeWanted();
    // The volume bar's own LayerManager surface (VolumeOsd::kSurfaceId once LayerManager made it, 0 = none). While the
    // picture is shown it goes FIRST in layer 0x80000000's render order: the first surface of a layer's
    // list is drawn on top. When the picture is hidden the order holds neither.
    // Main thread only, like setVisible(). applyOverlayOrder() rewrites the order now when the picture is shown
    // (false when it is hidden: the next show applies it then).
    void setOverlaySurface(int id) { overlay_surface_ = id > 0 ? id : 0; }
    int overlaySurface() const { return overlay_surface_; }
    bool applyOverlayOrder();

    // Queue the H.264 payload within an AA frame. Takes ownership of frame_data on a successful enqueue
    bool postVideoFrame(std::vector<uint8_t>& frame_data, size_t offset, size_t length, uint64_t pts = 0);
    bool postCodecConfig(const uint8_t* data, size_t length);

private:
    // VideoQueueItem and the queue itself: frame_queue.hpp.

    static void* workerThreadStub(void* arg);
    void workerLoop();
    bool startWorker();
    bool quiesceWorker(int timeoutMs);   // false: still busy
    bool createOwn();                    // decoder_mutex_ held
    void decodeOwn(VideoQueueItem& item);
    int64_t pictureWaitUs() const;       // queue_mutex_ held, queue not empty: until its oldest picture is due
    void showOwn();
    void hideOwn();

    bool is_initialized_;
    int panel_w_, panel_h_;
    bool visible_;                  // main thread only: the picture is wanted
    pthread_t worker_thread_;
    pthread_mutex_t queue_mutex_;
    pthread_cond_t queue_cond_;
    bool worker_running_;           // guarded by queue_mutex_
    bool accepting_;                // guarded by queue_mutex_: false once stop() began / no decoder
    bool worker_busy_;              // guarded by queue_mutex_: the worker is handling a popped item
    pthread_mutex_t decoder_mutex_;
    bool parked_;                   // guarded by decoder_mutex_: decoder closed while iDrive has the screen
    bool wait_idr_;                 // guarded by queue_mutex_: drop frames until an IDR (rebuilt mid-stream)
    uint32_t idr_dropped_;          // guarded by queue_mutex_
    bool idr_wanted_;               // guarded by queue_mutex_: a frame was lost and no keyframe was queued since
    int overlay_surface_;           // main thread only: the volume bar's surface, on top of the picture (0 = none)
    int own_height_;                // guarded by decoder_mutex_: the phone's picture height, 0 = the canvas (setStreamHeight)
    int own_open_height_;           // guarded by decoder_mutex_: what the open decoder was made for
    DcePlayer player_;              // open and close: decoder_mutex_; decode: worker
    bool own_blocked_;              // guarded by decoder_mutex_
    bool own_shown_;                // main thread only: the layer holds our surface
    uint32_t own_wait_ms_;          // main thread only: since when pictures wait for the surface, 0 = not
    bool own_wait_warned_;
    nbt::LayerClient layer_client_; // main thread only
    unsigned own_check_ticks_;      // main thread only: ticks while shown (the layer is checked every 4th)
    volatile bool own_failed_;      // worker -> main thread: the decoder has to be rebuilt
    volatile int own_failures_;     // in a row, without a minute of pictures or a new session in between
    FrameQueue frame_queue_;            // guarded by queue_mutex_
    nbt::RebuildHold rebuild_hold_;     // guarded by queue_mutex_
    struct frame_pace pace_;            // guarded by queue_mutex_: Android Auto's pictures shown evenly (NBT_VIDEO_SMOOTH)
    int64_t pace_said_us_;              // guarded by queue_mutex_
    std::vector<uint8_t> cached_codec_config_;
};

} // namespace nbt

#endif // VIDEO_MANAGER_HPP

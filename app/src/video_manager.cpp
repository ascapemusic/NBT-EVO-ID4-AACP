// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "video_manager.hpp"
#include "log_privacy.hpp"
#include "nbt_env.hpp"
#include "car_config.hpp"
#include "video/dce_rules.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>

// Seconds since the head unit booted (QNX CLOCK_MONOTONIC; the same clock as the log's [ t ] stamps).
static double uptimeS() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int64_t monotonicUs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static int vidEnvInt(const char* name, int def) {
    const char* e = getenv(name);
    return (e && *e) ? atoi(e) : def;
}

namespace nbt {

const int VideoManager::kSurface;
const char* const VideoManager::kWindowId = "1282";

VideoManager::VideoManager()
    : is_initialized_(false),
      panel_w_(0), panel_h_(0),
      visible_(false),
      worker_thread_(0),
      worker_running_(false),
      accepting_(false),
      worker_busy_(false),
      parked_(false),
      wait_idr_(false),
      idr_dropped_(0),
      idr_wanted_(false),
      overlay_surface_(0),
      own_height_(0), own_open_height_(0), own_blocked_(false), own_shown_(false), own_wait_ms_(0), own_wait_warned_(false),
      own_check_ticks_(0),
      own_failed_(false), own_failures_(0), frame_queue_(nbt::videoQueueCapacity()),
      rebuild_hold_(nbt::videoQueueCapacity()) {
    pthread_mutex_init(&queue_mutex_, NULL);
    pthread_mutex_init(&decoder_mutex_, NULL);
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);   // workerLoop() waits until a picture is due
    pthread_cond_init(&queue_cond_, &attr);
    pthread_condattr_destroy(&attr);
    pace_start(&pace_, 0);
    pace_said_us_ = 0;
    printf("[VideoManager] video queue capacity=%u frames (NBT_VIDEO_QUEUE; default 15)\n",
           static_cast<unsigned int>(frame_queue_.capacity()));
}

VideoManager::~VideoManager() {
    stop();
    pthread_mutex_destroy(&queue_mutex_);
    pthread_cond_destroy(&queue_cond_);
}

void* VideoManager::workerThreadStub(void* arg) {
    VideoManager* self = reinterpret_cast<VideoManager*>(arg);
    if (self) {
        self->workerLoop();
    }
    return NULL;
}

bool VideoManager::init(int panelW, int panelH) {
    panel_w_ = panelW;
    panel_h_ = panelH;
    is_initialized_ = true;
    if (!DcePlayer::available()) {
        printf("[VideoManager] Error: this unit has no video decoder library that nbt-aad knows\n");
        return false;
    }
    printf("[VideoManager] pictures go straight to the hardware decoder; decoder and window are created when a phone "
           "connects\n");
    int smooth = vidEnvInt("NBT_VIDEO_SMOOTH", 60);
    smooth = smooth < 0 ? 0 : smooth > 90 ? 90 : smooth;
    pace_start(&pace_, smooth * 1000L);   // before the worker starts
    printf("[VideoManager] Android Auto's pictures are held up to %d ms so that they are shown evenly (NBT_VIDEO_SMOOTH, "
           "0 = off)\n", smooth);
    own_shown_ = true;
    hideOwn();   // a killed nbt-aad may have left its surface in iDrive's layer
    return startWorker();
}

bool VideoManager::startWorker() {
    pthread_mutex_lock(&queue_mutex_);
    worker_running_ = true;
    pthread_mutex_unlock(&queue_mutex_);
    if (pthread_create(&worker_thread_, NULL, &VideoManager::workerThreadStub, this) != 0) {
        perror("[VideoManager] Warning: Failed to spawn video worker thread");
        pthread_mutex_lock(&queue_mutex_);
        worker_running_ = false;
        pthread_mutex_unlock(&queue_mutex_);
        return false;
    }
    printf("[VideoManager] Asynchronous video ingestion thread active.\n");
    return true;
}

void VideoManager::stop() {
    if (!is_initialized_) return;
    // From here on post*() are no-ops, so a late session thread cannot queue work.
    pthread_mutex_lock(&queue_mutex_);
    accepting_ = false;
    pthread_mutex_unlock(&queue_mutex_);

    setVisible(false);
    setScreenBlocked(true);   // closes decoder and window, also when a picture is stuck in the decoder

    pthread_mutex_lock(&queue_mutex_);
    bool had_worker = worker_running_;
    worker_running_ = false;
    pthread_cond_broadcast(&queue_cond_);
    pthread_mutex_unlock(&queue_mutex_);
    if (had_worker) {
        pthread_join(worker_thread_, NULL);
        worker_thread_ = 0;
    }
    pthread_mutex_lock(&queue_mutex_);
    frame_queue_.clear();
    pthread_mutex_unlock(&queue_mutex_);

    is_initialized_ = false;
    printf("[VideoManager] stopped, iDrive has the screen.\n");
}

// ---- the hardware decoder (video/dce_player.hpp) --------------------------------------------------------------------
// Decoder and window exist only
// while Android Auto may be on screen (setScreenBlocked(), parkDecoder()). iDrive's surface 256 stays visible underneath,
// so iDrive is what remains if this process dies.
static const char* const kLm = "/opt/sys/bin/LayerManagerControl";

static void readCommand(const char* cmd, char* out, size_t size) {
    FILE* p = popen(cmd, "r");
    const size_t n = p ? fread(out, 1, size - 1, p) : 0;
    if (p) pclose(p);
    out[n] = 0;
}

void VideoManager::holdFramesForRebuild() {
    pthread_mutex_lock(&queue_mutex_);
    const bool begin = !accepting_;
    if (begin) rebuild_hold_.begin();
    pthread_mutex_unlock(&queue_mutex_);
    if (begin) printf("[VideoManager] keeping the phone's pictures until the decoder is built\n");
}

bool VideoManager::createOwn() {
    if (own_blocked_ || own_failures_ >= 5) {
        pthread_mutex_lock(&queue_mutex_);
        rebuild_hold_.cancel();
        pthread_mutex_unlock(&queue_mutex_);
    }
    if (own_blocked_) { parked_ = true; return false; }
    if (own_failures_ >= 5) { parked_ = false; return false; }   // given up until the next session
    own_failed_ = false;
    own_open_height_ = own_height_ ? own_height_ : nbt::kCanvasHeight;
    const bool ok = player_.open(nbt::kCanvasWidth, own_open_height_, panel_w_,
                                 panel_h_, kWindowId);
    if (!ok && ++own_failures_ >= 5)
        printf("[VideoManager] the video decoder failed %d times in a row: no more attempts, iDrive keeps the screen\n",
               (int)own_failures_);
    pthread_mutex_lock(&queue_mutex_);
    accepting_ = ok;
    if (ok && parked_) { wait_idr_ = true; idr_dropped_ = 0; }   // mid-stream: nothing decodes before a keyframe
    const bool held = rebuild_hold_.on() || rebuild_hold_.overflowed();
    const unsigned heldSkipped = rebuild_hold_.skipped();
    const bool heldOverflow = rebuild_hold_.overflowed();
    size_t heldN = 0;
    if (ok && rebuild_hold_.on()) {
        heldN = rebuild_hold_.flushInto(frame_queue_);   // from a keyframe on: no wait for the next one
        if (heldN) { wait_idr_ = false; pthread_cond_signal(&queue_cond_); }
    } else {
        rebuild_hold_.cancel();
    }
    pthread_mutex_unlock(&queue_mutex_);
    if (held && ok)
        printf("[VideoManager] decoder built: %u pictures kept meanwhile go to it%s (%u before the keyframe left out)\n",
               (unsigned)heldN, heldOverflow ? " (more came than fit: waiting for the next keyframe)" :
               heldN ? "" : " (no keyframe yet: waiting for it)", heldSkipped);
    parked_ = !ok && own_failures_ < 5;
    return ok;
}

void VideoManager::setScreenBlocked(bool blocked) {
    pthread_mutex_lock(&decoder_mutex_);
    own_blocked_ = blocked;
    pthread_mutex_unlock(&decoder_mutex_);
    if (blocked) parkDecoder();
}

void VideoManager::decodeOwn(VideoQueueItem& item) {
    if (item.is_config || item.data.empty() || own_failed_) return;   // the config travels with every picture, see below
    const uint8_t* data = &item.data[item.data_offset];
    const bool config = item.inline_config_size && nbt::dceNeedsConfig(data, item.data_length);
    const DcePlayer::Result r = player_.decode(config ? item.inlineConfigData() : NULL,
                                               config ? item.inline_config_size : 0, data, item.data_length);
    if (r == DcePlayer::kOk) return;
    pthread_mutex_lock(&queue_mutex_);
    if (!frame_queue_.hasKeyframe()) idr_wanted_ = true;   // the damage stays until the next keyframe
    pthread_mutex_unlock(&queue_mutex_);
    if (r == DcePlayer::kFailed) own_failed_ = true;
}

// How long the worker still waits with the oldest picture. Never with a queue that grows: then the decoder is behind.
int64_t VideoManager::pictureWaitUs() const {
    static const size_t kPaceQueue = 6;
    const VideoQueueItem& next = frame_queue_.front();
    if (!next.due_us || frame_queue_.size() > kPaceQueue) return 0;
    const int64_t wait = next.due_us - monotonicUs();
    return wait > 100000 ? 0 : wait;   // more than the limit cannot be
}

// Main loop, every tick.
void VideoManager::service() {
    if (player_.busyMs() > 3000) {
        printf("[VideoManager] the video decoder has not answered for 3 s: nbt-aad ends, iDrive has the screen\n");
        fflush(stdout);
        _exit(3);
    }
    if (own_failed_) {
        printf("[VideoManager] the video decoder failed: building a new one\n");
        hideOwn();
        ++own_failures_;
        parkDecoder();   // the main loop sees decoderParked() and asks the phone for a keyframe
        return;
    }
    if (player_.pictures() > 1800) own_failures_ = 0;
    if (visible_ && own_shown_) {
        // Once a second: is the picture still in iDrive's layer? iDrive rewrites the order for some screens of its
        // own (a phone call, car 2026-12-15); the picture is then put back at once.
        if (++own_check_ticks_ % 4) return;
        char cmd[96], dump[2048];
        snprintf(cmd, sizeof(cmd), "%s get layer 0x80000000 2>&1", kLm);
        readCommand(cmd, dump, sizeof(dump));
        if (nbt::dceOrderLost(dump, kSurface)) {
            const char* o = strstr(dump, "render order");
            char was[96] = "";
            if (o) { snprintf(was, sizeof(was), "%s", o); char* nl = strchr(was, '\n'); if (nl) *nl = 0; }
            printf("[VideoManager] iDrive rewrote its layer without Android Auto (%s): putting the picture back\n", was);
            showOwn();
        }
        return;
    }
    if (!showPending() || !player_.pictures()) { own_wait_ms_ = 0; return; }
    // There are pictures: show them as soon as LayerManager has made the surface for our window.
    char cmd[96], dump[2048];
    snprintf(cmd, sizeof(cmd), "%s get surface %d 2>&1", kLm, kSurface);
    readCommand(cmd, dump, sizeof(dump));
    const char* k = strstr(dump, "native surface:");
    const long long native = k ? strtoll(k + 15, NULL, 10) : 0;
    if (native > 0 && native != 4294967295LL) showOwn();
    else if (!own_wait_ms_) own_wait_ms_ = (uint32_t)(uptimeS() * 1000) | 1u;
    else if (!own_wait_warned_ && (uint32_t)(uptimeS() * 1000) - own_wait_ms_ >= 10000u) {
        own_wait_warned_ = true;
        printf("[VideoManager] WARNING: LayerManager made no surface %d within 10 s: Android Auto cannot be shown\n",
               kSurface);
    }
}

static void orderText(const unsigned* ids, int n, char* out, size_t size) {
    size_t used = 0;
    out[0] = 0;
    for (int i = 0; i < n && used + 12 < size; ++i) used += snprintf(out + used, size - used, "%s0x%x", i ? "," : "", ids[i]);
}

void VideoManager::showOwn() {
    const double t0 = uptimeS();
    unsigned ids[nbt::LayerClient::kMax];
    int n = 0;
    if (layer_client_.show(kSurface, overlay_surface_, nbt::kDcePadX, nbt::kDcePadY, nbt::kPanelWidth,
                           nbt::kPanelHeight, panel_w_, panel_h_, ids, &n)) {
        char text[96];
        orderText(ids, n, text, sizeof(text));
        if (!own_shown_) printf("[VideoManager] Android Auto is on screen: surface %d, layer order %s (%.0f ms)\n",
                                kSurface, text, (uptimeS() - t0) * 1000);
        own_shown_ = true;
        return;
    }
    char cmd[1024], order[96], dump[2048];
    snprintf(cmd, sizeof(cmd), "%s get layer 0x80000000 2>&1", kLm);
    readCommand(cmd, dump, sizeof(dump));
    if (!nbt::dceRenderOrder(dump, kSurface, true, order, sizeof(order), overlay_surface_))
        printf("[VideoManager] the surfaces of iDrive's layer could not be read: using %s\n", order);
    const int s = kSurface;
    snprintf(cmd, sizeof(cmd),
             "%s set surface %d source region %d %d %d %d 2>/dev/null; "
             "%s set surface %d destination region 0 0 %d %d 2>/dev/null; "
             "%s set surface %d opacity 1.0 2>/dev/null; %s set surface %d visibility 1 2>/dev/null; "
             "%s set layer 0x80000000 render order %s 2>/dev/null",
             kLm, s, (int)nbt::kDcePadX, (int)nbt::kDcePadY, nbt::kPanelWidth, nbt::kPanelHeight, kLm, s,
             panel_w_, panel_h_, kLm, s, kLm, s, kLm, order);
    system(cmd);
    if (!own_shown_) printf("[VideoManager] Android Auto is on screen: surface %d, layer order %s\n", s, order);
    own_shown_ = true;
}

void VideoManager::hideOwn() {
    if (!own_shown_) return;
    own_shown_ = false;
    const double t0 = uptimeS();
    unsigned ids[nbt::LayerClient::kMax];
    int n = 0;
    if (layer_client_.hide(kSurface, overlay_surface_, ids, &n)) {
        char text[96];
        orderText(ids, n, text, sizeof(text));
        printf("[VideoManager] iDrive has the screen (layer order %s after %.0f ms)\n", text, (uptimeS() - t0) * 1000);
        return;
    }
    char cmd[256], order[96], dump[2048];
    // The picture goes first, then the layer gets back what others have in it.
    snprintf(cmd, sizeof(cmd), "%s set surface %d visibility 0 >/dev/null 2>&1; %s get layer 0x80000000 2>&1", kLm,
             kSurface, kLm);
    readCommand(cmd, dump, sizeof(dump));
    const double t1 = uptimeS();
    nbt::dceRenderOrder(dump, kSurface, false, order, sizeof(order), overlay_surface_);
    snprintf(cmd, sizeof(cmd), "%s set layer 0x80000000 render order %s 2>/dev/null", kLm, order);
    system(cmd);
    printf("[VideoManager] iDrive has the screen (picture off after %.0f ms, layer order %s after %.0f ms)\n",
           (t1 - t0) * 1000, order, (uptimeS() - t0) * 1000);
}

bool VideoManager::quiesceWorker(int timeoutMs) {
    pthread_mutex_lock(&queue_mutex_);
    accepting_ = false;
    frame_queue_.clear();
    pthread_mutex_unlock(&queue_mutex_);
    for (int i = 0; i < timeoutMs / 10; ++i) {
        pthread_mutex_lock(&queue_mutex_);
        bool busy = worker_busy_;
        pthread_mutex_unlock(&queue_mutex_);
        if (!busy) return true;
        usleep(10000);
    }
    printf("[VideoManager] Warning: video worker still busy after %d ms\n", timeoutMs);
    return false;
}

void VideoManager::setStreamHeight(int rows) {
    pthread_mutex_lock(&decoder_mutex_);
    own_height_ = rows;
    pthread_mutex_unlock(&decoder_mutex_);
}

bool VideoManager::prepareForSession() {
    if (!is_initialized_) return false;
    pthread_mutex_lock(&decoder_mutex_);
    if (player_.isOpen() && own_open_height_ != (own_height_ ? own_height_ : nbt::kCanvasHeight)) {
        pthread_mutex_unlock(&decoder_mutex_);
        parkDecoder();           // made for the other kind of phone
        pthread_mutex_lock(&decoder_mutex_);
    }
    const bool ready = player_.isOpen() || createOwn();
    pthread_mutex_unlock(&decoder_mutex_);
    return ready;
}

void VideoManager::parkDecoder() {
    if (!is_initialized_) return;
    pthread_mutex_lock(&decoder_mutex_);
    if (player_.isOpen()) {
        // A decoder call normally takes 15 ms. One that never returns holds the window, and with it the pipeline of
        // the reversing camera: only the end of the process releases that.
        if (!quiesceWorker(1000)) {
            printf("[VideoManager] the video decoder does not answer: nbt-aad ends, iDrive has the screen\n");
            fflush(stdout);
            _exit(3);
        }
        player_.close();
        parked_ = true;
    }
    own_failed_ = false;
    pthread_mutex_unlock(&decoder_mutex_);
}

bool VideoManager::waitingForKeyframe() {
    pthread_mutex_lock(&queue_mutex_);
    bool w = wait_idr_;
    pthread_mutex_unlock(&queue_mutex_);
    return w;
}

bool VideoManager::keyframeWanted() {
    pthread_mutex_lock(&queue_mutex_);
    bool w = idr_wanted_;
    pthread_mutex_unlock(&queue_mutex_);
    return w;
}

void VideoManager::clearKeyframeWanted() {
    pthread_mutex_lock(&queue_mutex_);
    idr_wanted_ = false;
    pthread_mutex_unlock(&queue_mutex_);
}

void VideoManager::releaseKeyframeWait() {
    pthread_mutex_lock(&queue_mutex_);
    if (wait_idr_) printf("[VideoManager] no keyframe after the decoder rebuild (%u frames dropped): passing frames on\n",
                          idr_dropped_);
    wait_idr_ = false;
    pthread_mutex_unlock(&queue_mutex_);
}

bool VideoManager::decoderParked() {
    pthread_mutex_lock(&decoder_mutex_);
    bool p = parked_ && !player_.isOpen();
    pthread_mutex_unlock(&decoder_mutex_);
    return p;
}

// ---- session lifecycle ------------------------------------------------------------------------
// Called from the AASession end-of-session callback (session thread). Memory-only and quick: it never
// touches the screen (setVisible() is owned by the main thread).
void VideoManager::endSession() {
    if (!is_initialized_) return;
    own_failures_ = 0;
    pthread_mutex_lock(&queue_mutex_);
    frame_queue_.clear();            // frames of the finished session must never reach the decoder
    cached_codec_config_.clear();    // the next session brings its own SPS/PPS
    pace_start(&pace_, pace_.limit);
    pthread_mutex_unlock(&queue_mutex_);
}

void VideoManager::setVisible(bool visible) {
    visible_ = visible;
    if (!visible) hideOwn();
    else if (own_shown_) showOwn();   // again, in case the HMI reordered its layer; the first time: service()
}

bool VideoManager::applyOverlayOrder() {
    if (!own_shown_) return false;    // the order is built from the layer as it is (showOwn)
    showOwn();
    return true;
}

// Debug aid: NBT_VIDEO_DUMP=1 (or a file name) writes the phone's raw H.264 (SPS/PPS + the first frames) to a file
// so the real canvas size, cropping and UI layout can be inspected offline with ffprobe/ffmpeg.
static FILE* g_dump = NULL;
static int g_dumpState = 0;        // 0 = not yet decided, 1 = active, 2 = off
static size_t g_dumpBytes = 0;
static int g_dumpFrames = 0;
static bool videoDumpMayRun() {
    if (g_dumpState == 1) return true;
    if (g_dumpState == 2) return false;
    const char* e = getenv("NBT_VIDEO_DUMP");
    if (!e || !*e) { g_dumpState = 2; return false; }
    return true;
}

static void dumpVideo(const uint8_t* d, size_t n, bool is_config) {
    if (g_dumpState == 0) {
        const char* e = getenv("NBT_VIDEO_DUMP");
        if (!e || !*e) { g_dumpState = 2; return; }
        const char* path = (e[0] == '1' && e[1] == 0) ? "/tmp/aa_video.h264" : e;
        g_dump = fopen(path, "wb");
        g_dumpState = g_dump ? 1 : 2;
        printf("[VideoManager] video dump to %s: %s\n", path, g_dump ? "enabled" : "OPEN FAILED");
    }
    if (g_dumpState != 1 || !g_dump) return;
    if (g_dumpBytes + n > (size_t)4 * 1024 * 1024 || g_dumpFrames > 150) {
        fclose(g_dump); g_dump = NULL; g_dumpState = 2;
        printf("[VideoManager] video dump complete (%d frames, %u bytes)\n", g_dumpFrames, (unsigned)g_dumpBytes);
        return;
    }
    fwrite(d, 1, n, g_dump);
    fflush(g_dump);
    g_dumpBytes += n;
    if (!is_config) ++g_dumpFrames;
}

bool VideoManager::postCodecConfig(const uint8_t* data, size_t length) {
    if (!data || length == 0) return false;
    pthread_mutex_lock(&queue_mutex_);
    if (!accepting_ && rebuild_hold_.on()) {   // decoder being built: the config travels with each kept picture
        cached_codec_config_.assign(data, data + length);
        pthread_mutex_unlock(&queue_mutex_);
        return true;
    }
    if (!accepting_) { pthread_mutex_unlock(&queue_mutex_); return false; }
    cached_codec_config_.assign(data, data + length);
    printf("[VideoManager] Cached codec config for in-band prepend (%u bytes):",
           static_cast<unsigned int>(length));
    for (size_t i = 0; i < length && i < 48; ++i) printf(" %02x", data[i]);
    printf("\n");
    dumpVideo(data, length, true);
    VideoQueueItem item;
    item.data.assign(data, data + length);
    item.pts = 0;
    item.is_config = true;
    item.is_idr = false;
    item.has_inline_config = false;
    item.raw_size = length;
    item.inline_config_size = 0;
    frame_queue_.push(item);   // config packets are not subject to the cap
    pthread_cond_signal(&queue_cond_);
    pthread_mutex_unlock(&queue_mutex_);
    return true;
}

// True if one of the first NAL units of this Annex-B access unit is an IDR slice (type 5).
static bool looksLikeIdr(const uint8_t* d, size_t n) {
    size_t lim = n < 128 ? n : 128;
    for (size_t i = 0; i + 3 < lim; ++i) {
        if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1) {
            if ((d[i + 3] & 0x1F) == 5) return true;
            i += 2;
        }
    }
    return false;
}

bool VideoManager::postVideoFrame(std::vector<uint8_t>& frame_data, size_t offset, size_t length, uint64_t pts) {
    if (length == 0 || offset > frame_data.size() || length > frame_data.size() - offset) return false;
    const uint8_t* data = &frame_data[offset];

    // IDR detection scans the H.264 access unit. Do that once, before taking queue_mutex_, so the network receive
    // thread does not hold the decoder worker behind the scan.
    const bool is_idr = looksLikeIdr(data, length);
    const int64_t arrival = pts ? monotonicUs() : 0;   // CarPlay's pictures have no pts: at once, as before

    // Video dumping is opt-in and may block on storage. Preserve the usual gating while keeping file I/O outside the
    // queue lock; in normal runs this branch is skipped entirely.
    if (videoDumpMayRun()) {
        pthread_mutex_lock(&queue_mutex_);
        const bool should_dump = accepting_ && (!wait_idr_ || is_idr);
        pthread_mutex_unlock(&queue_mutex_);
        if (should_dump) dumpVideo(data, length, false);
    }

    // Non-blocking enqueue: network thread pushes frame and returns immediately!
    pthread_mutex_lock(&queue_mutex_);
    const bool holding = !accepting_ && rebuild_hold_.on();   // decoder being built (holdFramesForRebuild)
    if (!accepting_ && !holding) { pthread_mutex_unlock(&queue_mutex_); return false; }
    if (wait_idr_ && !holding) {
        if (!is_idr) { ++idr_dropped_; pthread_mutex_unlock(&queue_mutex_); return true; }
        wait_idr_ = false;
        printf("[VideoManager] keyframe after the decoder rebuild (%u frames without one dropped)\n", idr_dropped_);
    }
    VideoQueueItem item;
    item.raw_size = length;
    item.inline_config_size = cached_codec_config_.size();
    item.has_inline_config = item.inline_config_size != 0;
    if (item.inline_config_size <= VideoQueueItem::kInlineConfigCapacity) {
        if (item.inline_config_size)
            memcpy(item.inline_config_data, &cached_codec_config_[0], item.inline_config_size);
    } else {
        item.large_inline_config.assign(cached_codec_config_.begin(), cached_codec_config_.end());
    }
    item.data_offset = offset;
    item.data_length = length;
    item.data.swap(frame_data);   // hand off the decrypted AA message without copying the H.264 access unit
    item.pts = pts;
    item.is_config = false;
    item.is_idr = is_idr;
    if (holding) {
        rebuild_hold_.offer(item);   // kept from the first keyframe on; else the picture is of no use
        frame_data.swap(item.data);
        frame_data.clear();
        pthread_mutex_unlock(&queue_mutex_);
        return true;
    }
    if (arrival) {
        item.arrival_us = arrival;
        item.due_us = pace_due(&pace_, (int64_t)pts, arrival);
    }
    // The queue takes the bytes (no copy), and drops the oldest plain frame when it is full (frame_queue.hpp).
    const FrameQueue::PushResult pushed = frame_queue_.push(item);
    // The slot's previous allocation (or the rejected input allocation) is now back in the session-thread scratch
    // vector. Keep its capacity for the next decrypted message instead of freeing it with this stack item.
    frame_data.swap(item.data);
    frame_data.clear();
    const size_t queued_before_push = frame_queue_.size() - (pushed == FrameQueue::kRejectedFullOfConfig ? 0 : 1);
    const size_t dropped_size = frame_queue_.lastDroppedSize();
    if (pushed != FrameQueue::kRejectedFullOfConfig) {
        // Every frame up to the next keyframe decodes against a dropped one. A keyframe already queued behind it
        // repairs the picture by itself; otherwise the phone has to be asked (keyframeWanted()).
        if (pushed == FrameQueue::kQueuedDroppedOldest && !frame_queue_.lastDropKeyframeBehind()) idr_wanted_ = true;
        if (item.is_idr) idr_wanted_ = false;   // the phone's keyframe repairs whatever was lost before it
        pthread_cond_signal(&queue_cond_);
    }
    pthread_mutex_unlock(&queue_mutex_);
    // Log after the unlock: with a slow log destination a printf under queue_mutex_ stalled the worker
    // and, through it, the session thread.
    if (pushed == FrameQueue::kRejectedFullOfConfig) {
        printf("[VideoManager] Warning: video queue full of codec config packets; rejecting %u byte frame.\n",
               static_cast<unsigned int>(length));
        return false;
    }
    if (pushed == FrameQueue::kQueuedDroppedOldest) {
        printf("[VideoManager] Warning: video queue full; dropped oldest non-config frame (%u bytes), queued=%u.\n",
               static_cast<unsigned int>(dropped_size), static_cast<unsigned int>(queued_before_push));
    }
    return true;
}

void VideoManager::workerLoop() {
    for (;;) {
        VideoQueueItem item;
        pthread_mutex_lock(&queue_mutex_);
        worker_busy_ = false;
        while (worker_running_) {
            if (frame_queue_.empty()) {
                pthread_cond_wait(&queue_cond_, &queue_mutex_);
                continue;
            }
            const int64_t wait = pictureWaitUs();
            if (wait <= 0) break;
            const int64_t until = monotonicUs() + wait;
            struct timespec ts;
            ts.tv_sec = (time_t)(until / 1000000);
            ts.tv_nsec = (long)(until % 1000000) * 1000;
            pthread_cond_timedwait(&queue_cond_, &queue_mutex_, &ts);   // the queue may be another one after it
        }
        if (!worker_running_) {
            pthread_mutex_unlock(&queue_mutex_);
            break;
        }
        frame_queue_.pop(item);   // not empty here; takes the bytes without a copy
        worker_busy_ = true;
        struct frame_pace said;
        pace_start(&said, 0);
        if (item.arrival_us) {
            const int64_t now = monotonicUs();
            pace_out(&pace_, (int64_t)item.pts, item.arrival_us, now);
            if (!pace_said_us_) pace_said_us_ = now;
            if (now - pace_said_us_ >= 60000000) {
                pace_said_us_ = now;
                said = pace_;
                pace_report(&pace_);
            }
        }
        pthread_mutex_unlock(&queue_mutex_);
        if (said.pictures)
            printf("[VideoSmooth] %u pictures, uneven: %u as they came, %u as they went on; held %ld ms on average, now %ld of "
                   "%ld ms; %u pauses of the phone\n", said.pictures, said.uneven_in, said.uneven_out,
                   (long)(said.held / said.pictures / 1000), said.delay / 1000, said.limit / 1000, said.phone_gaps);
        decodeOwn(item);
    }
}

} // namespace nbt

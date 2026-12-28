/* nbt_carplay: the car's own Bluetooth address, given to iOS (AirPlay bluetoothIDs, iAP2 Bluetooth transport
 * component) so the iPhone knows the CarPlay car and its Bluetooth car are one. With a made-up address, an iPhone on
 * the car's Bluetooth sent call audio over CarPlay while the car's own hands-free took the call and muted it; with the
 * real one, calls go over the car's Bluetooth hands-free and work (seen in a car, 2026-12-10).
 * The NBT keeps it in /var/opt/conn/bdaddr.txt as 12 hex digits ("02ABCD000764").
 * No other part of nbt_carplay is needed here, so test_btaddr_host.c tests it on the PC.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "cp.h"

extern char** environ;

static int hexval(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static int space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

int bt_address_parse(const char* text, unsigned char mac[6], char out[18])
{
    static const char d[] = "0123456789ABCDEF";
    unsigned char b[6];
    char sep = 0;
    unsigned k, any = 0, all = 0xff;
    while (space(*text))
        ++text;
    for (k = 0; k < 6; ++k) {
        const int hi = hexval(text[0]), lo = hi < 0 ? -1 : hexval(text[1]);
        if (lo < 0)
            return -1;
        b[k] = (unsigned char)(hi << 4 | lo);
        any |= b[k];
        all &= b[k];
        text += 2;
        if (k == 0 && (*text == ':' || *text == '-'))
            sep = *text;            /* the first gap decides: every gap the same, or none */
        if (k < 5 && sep) {
            if (*text != sep)
                return -1;
            ++text;
        }
    }
    while (space(*text))
        ++text;
    if (*text || !any || all == 0xff)
        return -1;
    for (k = 0; k < 6; ++k) {
        mac[k] = b[k];
        out[3 * k] = d[b[k] >> 4];
        out[3 * k + 1] = d[b[k] & 15];
        out[3 * k + 2] = k < 5 ? ':' : 0;
    }
    return 0;
}

int bt_address_read(const char* path, unsigned char mac[6], char out[18])
{
    char text[64];
    const int n = file_read(path, text, sizeof(text) - 1);
    if (n <= 0 || n >= (int)sizeof(text) - 1)
        return -1;
    text[n] = 0;
    return bt_address_parse(text, mac, out);
}

/* ---- the iPhone's Bluetooth audio, closed until the iPhone plays over CarPlay ----
 * At every CarPlay start the iPhone sends disableBluetooth with its own Bluetooth address: factory CarPlay drops the
 * phone's Bluetooth then. With the car's "Audio" left on for the iPhone, iOS put the music on the car's Bluetooth audio
 * after a call and kept it there; closing the iPhone's A2DP once made it stay on CarPlay, also after calls (in a car,
 * 2026-12-10). nbt_btaudio (src/android_auto/knob) does it over the car's Bluetooth service and keeps the calls.
 * Once was not enough (F15 2026-12-11): the car connects the A2DP again
 * about 1 s after a close, and with nothing playing yet iOS later played over the car's Bluetooth, with no CarPlay in
 * its sound output list. So nbt_btaudio now closes it whenever the car connects it, until the iPhone's first CarPlay
 * media stream (after which iOS kept the music on CarPlay, 12-10 and 12-11): bt_audio_media() tells it (SIGUSR2).
 * If the iPhone plays with no CarPlay media stream all the same, bt_audio_poll() asks it to close at once (SIGUSR1).
 * The car stopped reconnecting after 8 closes in 15 s (F15 11:28, no Bluetooth music after unplugging), so nbt_btaudio
 * stays until nbt_carplay has ended and then asks the car to connect the A2DP again if it is off.
 * Only with --hold-bt-audio since 2026-12-16: there was still no Bluetooth music after unplugging,
 * so the default is one close (--once) again.
 * That one close can miss: the car refused it while the A2DP was just connecting (18 Pro, 2026-12-16: "refused to close
 * A2DP_SOURCE (5, 6)", 45 s after the start), or connected the A2DP again before anything played (F15 12-11). So when
 * the iPhone plays with no CarPlay media stream, it is closed once more, while it plays: iOS then opened the media
 * stream within 0.1 s (12-11, session 3). At most BT_LATE_MAX times a run, BT_LATE_GAP_MS apart. */

#define BT_NUDGE_MS 1500   /* playing with no CarPlay media stream this long: close at once */
enum { BT_LATE_MAX = 6, BT_LATE_GAP_MS = 5000 };

static char g_drop_addr[18];
static pthread_mutex_t g_bt_m = PTHREAD_MUTEX_INITIALIZER;
static pid_t g_helper;      /* nbt_btaudio while it runs */
static int g_helper_once;   /* started with --once */
static int g_media_seen;    /* a CarPlay media stream opened in this run */
static int bt_audio_start(int once);

static void* bt_audio_wait(void* arg)
{
    const pid_t pid = (pid_t)(long)arg;
    int status = 0, r;
    while ((r = waitpid(pid, &status, 0)) < 0 && errno == EINTR)
        ;
    pthread_mutex_lock(&g_bt_m);
    g_helper = 0;
    pthread_mutex_unlock(&g_bt_m);
    if (r < 0)
        say("bt: nbt_btaudio: no exit status");
    else if (WIFEXITED(status))
        say("bt: nbt_btaudio ended, %s", WEXITSTATUS(status) == 0   ? "it closed the Bluetooth audio"
                                         : WEXITSTATUS(status) == 3 ? "the iPhone's Bluetooth audio was not connected"
                                         : WEXITSTATUS(status) == 4 ? "before it had to close anything"
                                         : WEXITSTATUS(status) == 5 ? "the car did not connect the Bluetooth audio again"
                                         : WEXITSTATUS(status) == 1 ? "the car did not close it"
                                                                    : "the car's Bluetooth service did not answer");
    else
        say("bt: nbt_btaudio ended by signal %d", WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    return 0;
}

void bt_audio_media(void)
{
    pid_t pid;
    pthread_mutex_lock(&g_bt_m);
    pid = g_media_seen || g_helper_once ? 0 : g_helper;
    g_media_seen = 1;
    pthread_mutex_unlock(&g_bt_m);
    if (pid > 0) {
        say("bt: the iPhone plays over CarPlay: nbt_btaudio stops closing its Bluetooth audio (connects it again when "
            "CarPlay is over)");
        kill(pid, SIGUSR2);
    }
}

void bt_audio_poll(long long now_ms, int playing, int media_on)
{
    static long long since;   /* the watch thread only */
    static int nudged, late;
    static long long late_since, late_at;
    pid_t pid;
    int idle;
    pthread_mutex_lock(&g_bt_m);
    pid = g_media_seen || g_helper_once ? 0 : g_helper;
    idle = !g_media_seen && !g_helper && g_opt.bt_audio_drop == 1 && g_drop_addr[0];
    pthread_mutex_unlock(&g_bt_m);
    if (!idle || !playing || media_on)
        late_since = 0;
    else if (!late_since)
        late_since = now_ms ? now_ms : 1;
    else if (late < BT_LATE_MAX && now_ms - late_since >= BT_NUDGE_MS && (!late || now_ms - late_at >= BT_LATE_GAP_MS)) {
        ++late;
        late_at = now_ms;
        late_since = 0;
        say("bt: the iPhone plays, but not over CarPlay: closing its Bluetooth audio now (%d. time)", late);
        bt_audio_start(1);
    }
    if (pid <= 0 || !playing || media_on) {
        since = 0;
        nudged = 0;
        return;
    }
    if (!since)
        since = now_ms ? now_ms : 1;
    else if (!nudged && now_ms - since >= BT_NUDGE_MS) {
        nudged = 1;
        say("bt: the iPhone plays, but not over CarPlay: nbt_btaudio closes its Bluetooth audio at once");
        kill(pid, SIGUSR1);
    }
}

int bt_audio_drop(const char* device_id)
{
    static int started;
    unsigned char mac[6];
    int once;
    if (started)
        return 0;
    if (!g_opt.bt_audio_drop) {
        say("bt: the iPhone asks to drop its Bluetooth; left alone (--keep-bt-audio)");
        return 0;
    }
    if (!device_id || bt_address_parse(device_id, mac, g_drop_addr) || strlen(device_id) != 17) {
        say("bt: disableBluetooth without a Bluetooth address");
        return -1;
    }
    if (access(BT_AUDIO_HELPER, X_OK)) {
        say("bt: the iPhone asks to drop its Bluetooth; %s is not there", BT_AUDIO_HELPER);
        return -1;
    }
    started = 1;
    /* one close: the default, and when the media stream already came */
    pthread_mutex_lock(&g_bt_m);
    once = g_media_seen || g_opt.bt_audio_drop != 2;
    pthread_mutex_unlock(&g_bt_m);
    if (bt_audio_start(once))
        return -1;
    say("bt: the iPhone asks to drop its Bluetooth (%s): closing only its Bluetooth audio, calls stay; %s", g_drop_addr,
        once ? "once" : "again whenever the car connects it, until it plays over CarPlay");
    return 0;
}

static int helper_spawn(char* const args[], int n_args, pid_t* pid);

/* nbt_btaudio for g_drop_addr */
static int bt_audio_start(int once)
{
    char* args[4];
    int r;
    pid_t pid;
    pthread_t t;
    args[0] = (char*)BT_AUDIO_HELPER;
    args[1] = g_drop_addr;
    args[2] = once ? (char*)"--once" : 0;
    args[3] = 0;
    r = helper_spawn(args, once ? 3 : 2, &pid);
    if (r) {
        say("bt: %s could not be started: %s", BT_AUDIO_HELPER, strerror(r));
        return -1;
    }
    pthread_mutex_lock(&g_bt_m);
    g_helper = pid;
    g_helper_once = once;
    pthread_mutex_unlock(&g_bt_m);
    if (pthread_create(&t, 0, bt_audio_wait, (void*)(long)pid) == 0)
        pthread_detach(t);
    return 0;
}

static int helper_spawn(char* const args[], int n_args, pid_t* pid_out)
{
    char* env[64];
    char** e;
    unsigned n = 0;
    int r;
    pid_t pid = 0;
    (void)n_args;
    /* the car's DSI library and the Bluetooth service's libraries (as nbt_btgap was run, 2026-12-10) */
    for (e = environ; *e && n < sizeof(env) / sizeof(env[0]) - 2; ++e)
        if (strncmp(*e, "LD_LIBRARY_PATH=", 16))
            env[n++] = *e;
    env[n++] = (char*)"LD_LIBRARY_PATH=/lib:/usr/lib:/opt/sys/lib:/opt/conn/lib:/opt/mm/lib";
    env[n] = 0;
#ifdef __QNXNTO__
    {   /* QNX's own spawn(), as nbt_decoder starts its helpers: posix_spawn failed on the car
         * ("could not be started", no reason logged); the helper writes into our log (fds 0-2) */
        const int fds[3] = {0, 1, 2};
        struct inheritance inh;
        memset(&inh, 0, sizeof(inh));
        /* a process group of its own: native_service ends nbt_carplay's whole group (SIGTERM, SIGKILL after 5 s), and
         * nbt_btaudio must outlive nbt_carplay to connect the Bluetooth audio again (it ends by itself after) */
        inh.flags = SPAWN_SETSIGMASK | SPAWN_SETGROUP;
        inh.pgroup = SPAWN_NEWPGROUP;
        sigemptyset(&inh.sigmask);
        /* held until nbt_btaudio has its handlers (it lets them through then): one sent at once would end it */
        sigaddset(&inh.sigmask, SIGUSR1);
        sigaddset(&inh.sigmask, SIGUSR2);
        pid = spawn(BT_AUDIO_HELPER, 3, fds, &inh, args, env);
        r = pid == -1 ? errno : 0;
    }
#else
    r = posix_spawn(&pid, BT_AUDIO_HELPER, 0, 0, args, env);
#endif
    *pid_out = pid;
    return r;
}

/* ---- a call over CarPlay while the car's Bluetooth phone has it too ----
 * Answered on the iPhone, iOS plays the call over CarPlay; the car's phone link (HFP) then builds connection 090, which
 * mutes CarPlay, and its program holds the microphone: silent both ways (18 Pro, 2026-12-16). Turned down, the call went
 * nowhere. So the phone link is closed once (nbt_btaudio --calls): CarPlay is heard at once, the car connects the link
 * again by itself 1 - 4 s later, and iOS then moves the running call to the car's phone. */
#define HFP_OFF CP_RAM "hfp-off"   /* nbt_btaudio: the link is closed */
enum { CALL_OVER_MS = 2000 };
static pid_t g_call_helper;         /* these four under g_bt_m */
static int g_call_starting;         /* bt_call_begin() waits for the close: the call's stream opens after it */
static int g_call_ending;           /* it was told that the call is over: it connects the link again and ends */
static long long g_call_over_since;

static void* bt_call_wait(void* arg)
{
    const pid_t pid = (pid_t)(long)arg;
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
    pthread_mutex_lock(&g_bt_m);
    if (g_call_helper == pid)
        g_call_helper = 0;
    pthread_mutex_unlock(&g_bt_m);
    say("bt: the phone link's helper ended (%d)", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    return 0;
}

static int call_begin(int wait_ms)
{
    char* args[4];
    pid_t pid = 0;
    pthread_t t;
    int r, running;
    const long long t0 = ms_now();
    pthread_mutex_lock(&g_bt_m);
    if (g_call_helper > 0 && g_call_ending) {   /* the next call while it still connects the link again: a new one */
        kill(g_call_helper, SIGKILL);
        g_call_helper = 0;
    }
    running = g_call_helper > 0;
    g_call_starting = 1;
    g_call_ending = 0;
    g_call_over_since = 0;
    pthread_mutex_unlock(&g_bt_m);
    if (!g_drop_addr[0] || access(BT_AUDIO_HELPER, X_OK)) {
        say("bt: the phone link stays: %s", g_drop_addr[0] ? BT_AUDIO_HELPER " is not there" : "no address of the iPhone");
        return -1;
    }
    if (!running) {
        unlink(HFP_OFF);
        args[0] = (char*)BT_AUDIO_HELPER;
        args[1] = g_drop_addr;
        args[2] = (char*)"--calls";
        args[3] = 0;
        r = helper_spawn(args, 3, &pid);
        if (r) {
            say("bt: %s could not be started: %s", BT_AUDIO_HELPER, strerror(r));
            return -1;
        }
        pthread_mutex_lock(&g_bt_m);
        g_call_helper = pid;
        pthread_mutex_unlock(&g_bt_m);
        if (pthread_create(&t, 0, bt_call_wait, (void*)(long)pid) == 0)
            pthread_detach(t);
    }
    while (access(HFP_OFF, F_OK) && ms_now() - t0 < wait_ms)
        usleep(10000);
    say("bt: the car's phone link is %s after %lld ms", access(HFP_OFF, F_OK) ? "NOT closed" : "closed", ms_now() - t0);
    return access(HFP_OFF, F_OK) ? -1 : 0;
}

int bt_call_begin(int wait_ms)
{
    const int r = call_begin(wait_ms);
    pthread_mutex_lock(&g_bt_m);
    g_call_starting = 0;
    g_call_over_since = 0;
    pthread_mutex_unlock(&g_bt_m);
    return r;
}

void bt_call_poll(long long now_ms, int call_on)
{
    pthread_mutex_lock(&g_bt_m);
    if (g_call_helper <= 0 || g_call_starting || g_call_ending || call_on)
        g_call_over_since = 0;
    else if (!g_call_over_since)
        g_call_over_since = now_ms ? now_ms : 1;
    else if (now_ms - g_call_over_since >= CALL_OVER_MS) {
        g_call_ending = 1;
        say("bt: no call over CarPlay any more: the car's phone link comes back");
        kill(g_call_helper, SIGTERM);
    }
    pthread_mutex_unlock(&g_bt_m);
}

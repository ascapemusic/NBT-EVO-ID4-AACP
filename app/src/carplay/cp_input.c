/* nbt_carplay: the iDrive controller and the steering wheel keys to CarPlay.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * nbt_knob writes one line per event into input.fifo, as for Android Auto: "R 65536 <delta>" (turn) and
 * "K <Android key code> <1 down | 0 up>". Here they become HID reports over AirPlay's event connection:
 *   turn -> knob wheel (one report per step, then a rest report); NBT_KNOB_INVERT / --knob-invert turns it around;
 *   held and added up while the iPhone has more than WHEEL_BACKLOG messages unanswered, sent once it has caught up or
 *   after WHEEL_HOLD_MS (turned fast, an iPhone fell 129 messages behind in 7 s and
 *   carried on turning after the hand had stopped)
 *   tilt up / down / left / right (19-22) -> knob y -127 / +127, x -127 / +127 for TILT_MS, then rest (a nudge)
 *   push (23) -> knob select held while pressed; BACK (4) -> knob back; HOME (3) -> knob home
 *   BACK that changes nothing on the screen (an app's first page) -> knob home 0.8 s later (back_home.h)
 *   MEDIA (65537) -> Now Playing, TEL (65540) -> the Phone app, NAV (65538) -> the navigation app (requestUI; the
 *   controller's keys)
 *   media keys: PLAY_PAUSE 85, PLAY 126, PAUSE 127, NEXT 87, PREVIOUS 88 -> the media HID (1 play, 2 pause,
 *   3 play/pause, 4 next, 5 previous; then 0)
 *   phone button (79, the steering wheel's) -> the telephony HID: answers a ringing call, ends any other; only
 *   while calls go over CarPlay (its own sound): else the car's Bluetooth telephone has the call and iDrive the button
 *   voice (84, the long press of the steering wheel button) -> Siri
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>
#include <unistd.h>
#include "cp.h"
#include "back_home.h"

static int g_select, g_back, g_home;
static pthread_mutex_t g_bh_m = PTHREAD_MUTEX_INITIALIZER;   /* the input thread and the watch thread */
static struct back_home g_bh;

/* A tilt is the knob at the end of its travel for a moment (upstream PR 106, JayJay3071/nbt-android-auto).
 * X and Y are absolute axes of -127..127 (KNOB_DESCRIPTOR), and iOS takes the middle tenth of such an axis as rest
 * (IOHIDFamily, IOHIDEventDriver.cpp: kDefaultPreferredAxisRemovalPercentage, -12..12 here), so a value of 1 never
 * leaves the middle. TILT_MS: the end of the axis for 80 ms, then rest, is the pattern reported as working in a car
 * (the public st1ng/nbtevo-carplay-advanced, src/pinch.c, an NBT Evo with the same X / Y descriptor: +-1 "moved
 * nothing" there); why 80 ms and not less is not said there. PR author's car, 2026-12-08 (F11, iPhone 15, iOS 27.2):
 * the focus moves in all four directions. The wait is in the thread that reads input.fifo, so a key right after a
 * tilt is sent up to 80 ms later; tilts come from a hand, a few a second. */
enum { TILT = 127, TILT_MS = 80 };

static void knob(int x, int y, int wheel)
{
    unsigned char r[4];
    r[0] = (unsigned char)((g_select ? 1 : 0) | (g_home ? 2 : 0) | (g_back ? 4 : 0));
    r[1] = (unsigned char)(signed char)x;
    r[2] = (unsigned char)(signed char)y;
    r[3] = (unsigned char)(signed char)wheel;
    airplay_hid(HID_KNOB, r, 4);
}

static volatile int g_play_later;

/* NAV: "maps:", as both upstream projects (valinet/nbt-aacp, JayJay3071/nbt-android-auto: "NAV opens current navigation
 * app"). Which app iOS opens for it while Waze or Google Maps guides is not known (2026-12-16: no document says it, not
 * tried in a car yet); another URL for a try in the car: NBT_CP_NAV_URL in the file "settings". */
static volatile long long g_nav_at;   /* the last NAV, for the log line 2 s later */

static void open_navigation(void)
{
    const char* url = getenv("NBT_CP_NAV_URL");
    say("input: NAV: the navigation app (route guidance %d: -1 none, 0 / 1 shown in its app)", iap2_route());
    airplay_request_ui(url && url[0] ? url : "maps:");
    g_nav_at = ms_now();
}

static void media(unsigned code)
{
    unsigned char r = (unsigned char)code;
    airplay_hid(HID_MEDIA, &r, 1);
    r = 0;
    airplay_hid(HID_MEDIA, &r, 1);
}

/* the telephony HID: one byte, the index into the descriptor's usages (1 = hook switch, 3 = drop), then 0 */
static void phone(unsigned code)
{
    unsigned char r = (unsigned char)code;
    airplay_hid(HID_PHONE, &r, 1);
    r = 0;
    airplay_hid(HID_PHONE, &r, 1);
}

/* NBT, car 2026-11-27: the hook switch answers a ringing call and resumes a held one, but on an active call it sometimes
 * ended it and sometimes put it on hold; Drop ends it (and cancels a call being dialled) */
static void phone_button(void)
{
    const int st = iap2_call;
    if (!g_opt.audio)
        say("input: phone button: calls are the car's Bluetooth telephone's: left to iDrive");
    else if (st == 2 || st == 5) {
        say("input: phone button, call %d: hook switch", st);
        phone(1);
    } else if (st == 1 || st == 3 || st == 4 || (!st && audio_call_on())) {   /* 0: the iAP2 link went, the call did not */
        say("input: phone button, call %d: drop", st);
        phone(3);
    } else
        say("input: phone button, no call");
}

void input_media_pause(void)
{
    media(2);
}

/* the watch thread: BACK left the picture as it was -> CarPlay's home screen */
static void back_home_poll(long long now_ms)
{
    unsigned changed = 0;
    int r;
    pthread_mutex_lock(&g_bh_m);
    r = back_home_due(&g_bh, now_ms, screen_change(), &changed);
    pthread_mutex_unlock(&g_bh_m);
    if (!r)
        return;
    if (r == 1)
        say("input: BACK: the picture changed (%u)", changed);
    else if (airplay_in_call() || link_hidden() || back_home_off())
        say("input: BACK: the picture stayed (%u), left alone", changed);
    else {
        say("input: BACK: the picture stayed (%u): CarPlay's home screen", changed);
        g_home = 1;
        knob(0, 0, 0);
        usleep(TILT_MS * 1000);
        g_home = 0;
        knob(0, 0, 0);
    }
}

void input_poll(long long now_ms)
{
    static long long since;   /* the watch thread only */
    back_home_poll(now_ms);
    if (g_nav_at && now_ms - g_nav_at >= 2000) {
        g_nav_at = 0;
        say("input: NAV: 2 s later: route guidance %d", iap2_route());
    }
    if (!g_play_later || audio_call_on() || airplay_in_call()) {
        since = 0;
        return;
    }
    if (!since)
        since = now_ms ? now_ms : 1;
    else if (now_ms - since >= 1500) {
        g_play_later = 0;
        since = 0;
        const int on = audio_media_on();
        say("input: the call is over: %s", on ? "the iPhone plays already" : "play");
        if (!on)
            media(1);
    }
}

/* a new session: a button let go between two sessions was never seen here, and stayed down for the next iPhone. Nor does
 * "play" after a call belong to an iPhone that did not have the call. */
void input_session(void)
{
    g_select = g_back = g_home = 0;
    g_play_later = 0;
}

/* the turns read and not sent yet (the thread that reads the key lines only) */
static int g_wheel;
static long long g_wheel_held;   /* since when they wait for the iPhone (0: they do not) */
enum { WHEEL_BACKLOG = 4, WHEEL_HOLD_MS = 1000 };

/* force: a key follows, the turns go before it */
static void wheel_flush(int force)
{
    if (!g_wheel) {
        g_wheel_held = 0;
        return;
    }
    if (!force && airplay_event_backlog() > WHEEL_BACKLOG) {
        const long long now = ms_now();
        if (!g_wheel_held)
            g_wheel_held = now;
        if (now - g_wheel_held < WHEEL_HOLD_MS)
            return;   /* the reading thread asks again */
    }
    g_wheel_held = 0;
    while (g_wheel) {
        const int step = g_wheel > 127 ? 127 : g_wheel < -127 ? -127 : g_wheel;
        knob(0, 0, step);
        g_wheel -= step;
    }
    knob(0, 0, 0);
}

int input_turns(void)
{
    if (airplay_connected())
        wheel_flush(0);
    else
        g_wheel = 0;
    return g_wheel != 0;
}

void input_line(const char* l)
{
    unsigned code;
    int value;
    const int key = sscanf(l, "K %u %d", &code, &value) == 2;
    pthread_mutex_lock(&g_bh_m);
    if (key && code == 4)
        back_home_key(&g_bh, value != 0, ms_now(), screen_change());
    else if (l[0] != 'V')   /* the volume is no key of the driver's on the screen */
        back_home_other(&g_bh);
    pthread_mutex_unlock(&g_bh_m);
    if (sscanf(l, "R %u %d", &code, &value) == 2) {
        g_wheel += value;   /* sent by input_turns() */
        return;
    }
    if (!key)
        return;
    wheel_flush(1);
    switch (code) {
    case 19:
    case 20:
    case 21:
    case 22:
        if (value) {
            knob(code == 21 ? -TILT : code == 22 ? TILT : 0, code == 19 ? -TILT : code == 20 ? TILT : 0, 0);
            usleep(TILT_MS * 1000);
            knob(0, 0, 0);
        }
        break;
    case 23:
        g_select = value != 0;
        knob(0, 0, 0);
        break;
    case 4:
        g_back = value != 0;
        knob(0, 0, 0);
        break;
    case 3:
        g_home = value != 0;
        knob(0, 0, 0);
        break;
    case 85:
        /* nbt_knob sends "play again" 2 s after the car's call connection went; with the phone link closed for a CarPlay
         * call that is in the middle of the call: kept until the call is over */
        if (value && audio_call_on()) {
            g_play_later = 1;
            say("input: play / pause during a CarPlay call: kept until it is over");
        } else if (value) {
            if (audio_media_on())   /* this press pauses */
                audio_media_pause();
            else
                audio_media_resume();
            media(3);
        }
        break;
    case 126:
        if (value) {
            audio_media_resume();
            media(1);
        }
        break;
    case 127:
        if (value) {
            if (audio_media_on())
                audio_media_pause();
            media(2);
        }
        break;
    case 87:
        if (value) {
            if (audio_playing)
                audio_media_skip();
            media(4);
        }
        break;
    case 88:
        if (value) {
            if (audio_playing)
                audio_media_skip();
            media(5);
        }
        break;
    case 79:
        if (value)
            phone_button();
        break;
    case 84:
        if (value)
            airplay_siri();
        break;
    case 65537:
        if (value)
            airplay_request_ui("nowplaying:");
        break;
    case 65538:
        if (value)
            open_navigation();
        break;
    case 5:       /* COM, the phone button of newer controllers */
    case 65540:
        if (value)
            airplay_request_ui("mobilephone:");
        break;
    default:
        break;
    }
}

static void* input_thread(void* arg)
{
    char buf[512];
    unsigned n = 0;
    int fd;
    (void)arg;
    /* read and write: the FIFO never reports end of file while nbt_knob is restarted */
    fd = open(g_opt.input, O_RDWR);
    if (fd < 0) {
        say("input: %s: %s (no knob)", g_opt.input, strerror(errno));
        return 0;
    }
    say("input: key lines from %s", g_opt.input);
    while (!g_stop) {
        ssize_t r;
        if (n >= sizeof(buf) - 1)   /* a line longer than the buffer: dropped */
            n = 0;
        char *p, *e;
        if (g_wheel) {   /* turns waiting for the iPhone: asked again until a line comes */
            fd_set rd;
            struct timeval tv = {0, INPUT_TURNS_MS * 1000};
            FD_ZERO(&rd);
            FD_SET(fd, &rd);
            if (select(fd + 1, &rd, 0, 0, &tv) == 0) {
                input_turns();
                continue;
            }
        }
        r = read(fd, buf + n, sizeof(buf) - 1 - n);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            break;
        n += (unsigned)r;
        buf[n] = 0;
        p = buf;
        while ((e = strchr(p, '\n')) != 0) {
            *e = 0;
            if (airplay_connected())
                input_line(p);
            p = e + 1;
        }
        input_turns();
        n = (unsigned)(buf + n - p);
        memmove(buf, p, n);
    }
    close(fd);
    return 0;
}

void input_start(void)
{
    pthread_t t;
    if (!g_opt.input || !g_opt.input[0])
        return;
    if (!pthread_create(&t, 0, input_thread, 0))
        pthread_detach(t);
}

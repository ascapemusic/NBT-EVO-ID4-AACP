/* nbt_carplay host test: the key lines of input.fifo as knob HID reports (cp_input.c's input_line()).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kammelleon (upstream PR 106, JayJay3071/nbt-android-auto; stubs fitted to this tree's cp_input.c)
 *
 *   gcc -std=gnu99 -Wall -Wextra -Isrc/carplay src/carplay/test_input_host.c -lpthread -o test_input
 *   ./test_input        (exit 0 = every check passed)
 *
 * Checks what a tilt sends (the end of the axis in its direction, the rest report TILT_MS later, nothing on the
 * release), and that turns, the push and BACK send what they did. MEDIA, TEL and NAV ask for Now Playing,
 * the Phone app and the navigation app; a BACK that changes nothing on the screen asks for the home screen 0.8 s later, any other does not.
 */
#include <time.h>
#include "cp_input.c"

struct cp_options g_opt;
volatile int g_stop;

static struct { unsigned uid, n; unsigned char r[4]; long long at; } g_sent[32];
static unsigned g_count;
static int g_bad;

long long ms_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void airplay_hid(unsigned uid, const unsigned char* report, unsigned n)
{
    if (g_count < 32 && n <= 4) {
        g_sent[g_count].uid = uid;
        g_sent[g_count].n = n;
        memcpy(g_sent[g_count].r, report, n);
        g_sent[g_count].at = ms_now();
        g_count++;
    }
}

void say(const char* f, ...) { (void)f; }
void airplay_siri(void) {}
int airplay_connected(void) { return 1; }
static int g_backlog;
int airplay_event_backlog(void) { return g_backlog; }
static int g_calling, g_ui;
static char g_url[40];
static unsigned g_picture;
int airplay_in_call(void) { return g_calling; }
static int g_stream;
int audio_call_on(void) { return g_stream; }
volatile int iap2_call;
volatile int audio_playing;
static int g_paused, g_resumed, g_skipped;
void audio_media_pause(void) { g_paused++; }
void audio_media_resume(void) { g_resumed++; }
void audio_media_skip(void) { g_skipped++; }
static int g_music;
int audio_media_on(void) { return g_music; }
int iap2_route(void) { return -1; }
int link_hidden(void) { return 0; }
unsigned screen_change(void) { return g_picture; }
void airplay_request_ui(const char* url) { g_ui++; snprintf(g_url, sizeof(g_url), "%s", url); }

static void check(const char* what, int ok)
{
    printf("%-58s %s\n", what, ok ? "ok" : "WRONG");
    g_bad += !ok;
}

static int knob_is(unsigned i, int buttons, int x, int y, int wheel)
{
    return i < g_count && g_sent[i].uid == HID_KNOB && g_sent[i].n == 4 && g_sent[i].r[0] == buttons &&
           (signed char)g_sent[i].r[1] == x && (signed char)g_sent[i].r[2] == y && (signed char)g_sent[i].r[3] == wheel;
}

int main(void)
{
    static const struct { const char *down, *up, *name; int x, y; } tilt[] = {
        {"K 19 1", "K 19 0", "tilt up: y -127, then rest", 0, -127},
        {"K 20 1", "K 20 0", "tilt down: y 127, then rest", 0, 127},
        {"K 21 1", "K 21 0", "tilt left: x -127, then rest", -127, 0},
        {"K 22 1", "K 22 0", "tilt right: x 127, then rest", 127, 0}};
    unsigned i;
    for (i = 0; i < 4; i++) {
        long long held;
        g_count = 0;
        input_line(tilt[i].down);
        check(tilt[i].name, g_count == 2 && knob_is(0, 0, tilt[i].x, tilt[i].y, 0) && knob_is(1, 0, 0, 0, 0));
        held = g_count == 2 ? g_sent[1].at - g_sent[0].at : -1;
        printf("    held %lld ms\n", held);
        check("    the rest report comes 80 ms later (70..200 on this PC)", held >= 70 && held <= 200);
        g_count = 0;
        input_line(tilt[i].up);
        check("    nothing on the release", g_count == 0);
    }
    g_count = 0;
    input_line("R 65536 2");
    check("a turn is sent once no more lines wait", g_count == 0 && !input_turns());
    check("turn 2: one report with wheel 2, then rest",
          g_count == 2 && knob_is(0, 0, 0, 0, 2) && knob_is(1, 0, 0, 0, 0));
    g_count = 0;
    input_line("R 65536 -1");
    input_turns();
    check("turn -1: wheel -1, then rest", g_count == 2 && knob_is(0, 0, 0, 0, -1) && knob_is(1, 0, 0, 0, 0));
    /* an iPhone that is behind: the turns are added up, sent when it has caught up, before a key, or after a second */
    g_count = 0;
    g_backlog = 5;
    for (i = 0; i < 10; i++) {
        input_line("R 65536 3");
        if (!input_turns())
            break;
    }
    check("5 answers missing: 10 turns are held", i == 10 && g_count == 0);
    g_backlog = 4;
    check("the iPhone has caught up: one report with all of them",
          !input_turns() && g_count == 2 && knob_is(0, 0, 0, 0, 30) && knob_is(1, 0, 0, 0, 0));
    g_count = 0;
    g_backlog = 50;
    input_line("R 65536 4");
    input_line("R 65536 -1");
    input_turns();
    input_line("K 23 1");
    check("a key does not wait: the turns, then the key", g_count == 3 && knob_is(0, 0, 0, 0, 3) && knob_is(1, 0, 0, 0, 0) && knob_is(2, 1, 0, 0, 0));
    input_line("K 23 0");
    g_count = 0;
    input_line("R 65536 200");
    input_turns();
    {
        const long long t = ms_now();
        while (input_turns() && ms_now() - t < 3000)
            usleep(INPUT_TURNS_MS * 1000);
        check("held for a second at most; 200 steps in two reports", ms_now() - t >= 900 && ms_now() - t < 1500 && g_count == 3 &&
              knob_is(0, 0, 0, 0, 127) && knob_is(1, 0, 0, 0, 73) && knob_is(2, 0, 0, 0, 0));
    }
    g_backlog = 0;
    g_count = 0;
    input_line("K 23 1");
    input_line("K 21 1");
    input_line("K 23 0");
    check("push held over a tilt: select stays in the tilt's reports",
          g_count == 4 && knob_is(0, 1, 0, 0, 0) && knob_is(1, 1, -127, 0, 0) && knob_is(2, 1, 0, 0, 0) &&
              knob_is(3, 0, 0, 0, 0));
    g_count = 0;
    input_line("K 4 1");
    input_line("K 4 0");
    check("BACK: back held, then released", g_count == 2 && knob_is(0, 4, 0, 0, 0) && knob_is(1, 0, 0, 0, 0));
    g_ui = 0;
    input_line("K 65537 1");
    input_line("K 65537 0");
    check("MEDIA: Now Playing, once", g_ui == 1 && !strcmp(g_url, "nowplaying:"));
    input_line("K 65540 1");
    input_line("K 65540 0");
    check("TEL: the Phone app, once", g_ui == 2 && !strcmp(g_url, "mobilephone:"));
    g_ui = 1;
    g_url[0] = 0;
    input_line("K 5 1");
    input_line("K 5 0");
    check("COM: the Phone app too, once", g_ui == 2 && !strcmp(g_url, "mobilephone:"));
    input_line("K 65538 1");
    input_line("K 65538 0");
    check("NAV: the navigation app, once", g_ui == 3 && !strcmp(g_url, "maps:"));
    setenv("NBT_CP_NAV_URL", "waze:", 1);
    input_line("K 65538 1");
    check("NAV with NBT_CP_NAV_URL: that URL", g_ui == 4 && !strcmp(g_url, "waze:"));
    setenv("NBT_CP_NAV_URL", "", 1);
    input_line("K 65538 1");
    check("NAV with an empty NBT_CP_NAV_URL: maps:", g_ui == 5 && !strcmp(g_url, "maps:"));
    unsetenv("NBT_CP_NAV_URL");
    {
        static const struct { const char* name; unsigned picture; const char* then; int calling, held, home; } back[] = {
            {"BACK, the picture stays: home", 0, 0, 0, 0, 1},
            {"BACK, a clock or progress bar moves: home", 900, 0, 0, 0, 1},
            {"BACK, the page before comes: no home", 20000, 0, 0, 0, 0},
            {"BACK, then a turn: no home", 0, "R 65536 1", 0, 0, 0},
            {"BACK, then the volume: home", 0, "V 30 0", 0, 0, 1},
            {"BACK, then MEDIA: no home", 0, "K 65537 1", 0, 0, 0},
            {"BACK in a call: no home", 0, 0, 1, 0, 0},
            {"BACK held for long: no home", 0, 0, 0, 2000, 0}};
        for (i = 0; i < sizeof(back) / sizeof(back[0]); i++) {
            long long t;
            unsigned k;
            int homes = 0, early;
            g_calling = back[i].calling;
            input_line("K 4 1");
            if (back[i].held)
                g_bh.at -= back[i].held;
            input_line("K 4 0");
            g_picture += back[i].picture;
            if (back[i].then)
                input_line(back[i].then);
            g_count = 0;
            t = ms_now();
            input_poll(t + 600);
            early = g_count != 0;
            input_poll(t + 1000);
            input_poll(t + 1200);
            for (k = 0; k < g_count; k++)
                homes += knob_is(k, 2, 0, 0, 0);
            check(back[i].name, !early && homes == back[i].home && (!homes || knob_is(g_count - 1, 0, 0, 0, 0)));
        }
    }
    {   /* the wheel's phone button: 0 = nothing, 1 = hook switch, 3 = drop, each followed by 0 */
        static const struct { const char* name; int own, call, stream, code; } button[] = {
            {"phone button, calls over Bluetooth: iDrive's", 0, 2, 0, 0}, {"phone button, no call: nothing", 1, 0, 0, 0},
            {"phone button, ringing: answered", 1, 2, 0, 1}, {"phone button, on hold: resumed", 1, 5, 0, 1},
            {"phone button, dialling: ended", 1, 1, 0, 3}, {"phone button, connecting: ended", 1, 3, 0, 3},
            {"phone button, talking: ended", 1, 4, 1, 3}, {"phone button, already ending: nothing", 1, 6, 1, 0},
            {"phone button, only the sound says there is a call: ended", 1, 0, 1, 3}};
        for (i = 0; i < sizeof(button) / sizeof(button[0]); i++) {
            g_count = 0;
            g_opt.audio = button[i].own;
            iap2_call = button[i].call;
            g_stream = button[i].stream;
            input_line("K 79 1");
            input_line("K 79 0");
            check(button[i].name, !button[i].code ? g_count == 0 :
                  g_count == 2 && g_sent[0].uid == HID_PHONE && g_sent[0].n == 1 && g_sent[0].r[0] == button[i].code && !g_sent[1].r[0]);
        }
    }
    {   /* play / pause goes by whether music plays, not by the last report (audio_playing) */
        static const struct { const char* name; const char* key; int report, music, paused, resumed; } keys[] = {
            {"play / pause, music plays: pause", "K 85 1", 0, 1, 1, 0}, {"play / pause, no music: play", "K 85 1", 1, 0, 0, 1},
            {"play / pause, reports over, no music: play", "K 85 1", -1, 0, 0, 1}, {"pause, no music: nothing held back", "K 127 1", 1, 0, 0, 0},
            {"pause, music plays: pause", "K 127 1", -1, 1, 1, 0}};
        g_stream = 0;
        for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
            g_paused = g_resumed = 0;
            audio_playing = keys[i].report;
            g_music = keys[i].music;
            input_line(keys[i].key);
            check(keys[i].name, g_paused == keys[i].paused && g_resumed == keys[i].resumed);
        }
        g_skipped = 0;
        audio_playing = -1;
        input_line("K 87 1");
        input_line("K 88 1");
        check("next / previous, reports over: nothing stays held back", g_skipped == 2);
    }
    printf(g_bad ? "FAILED: %d\n" : "all as intended\n", g_bad);
    return g_bad != 0;
}

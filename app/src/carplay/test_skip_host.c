/* SPDX-License-Identifier: GPL-3.0-only
 * Host test (tests/test_carplay_host.sh, part sound): next / previous on the steering wheel with the real cp_audio.c. The new
 * track is played from its first sound, a track change is not taken for a pause, and the tuning file still works. Then play / pause
 * once the iPhone's reports have ended. */
#include "cp_audio.c"
#undef NDEBUG
#include <assert.h>

enum { N = 1024, OLD = 1000, NEW = 3000 };
static struct stream s;
static unsigned ts, seq;

static void feed(int value, int packets)   /* as they come from the iPhone, here 48 kHz LPCM */
{
    static short dec[5760 * 2];
    unsigned char pcm[N * 4];
    int k;
    unsigned i;
    for (k = 0; k < packets; ++k, ts += N, ++seq) {
        for (i = 0; i < N * 2; ++i) {
            pcm[2 * i] = (unsigned char)(value >> 8);
            pcm[2 * i + 1] = (unsigned char)value;
        }
        process_audio_packet(&s, dec, pcm, sizeof(pcm), ts, seq & 0xffff, 0, 96);
    }
}

static unsigned drain(int value)   /* what the output gets: how much of it is this sound */
{
    int l, r;
    unsigned n = 0;
    while (g_q[Q_MEDIA].count && q_take(&g_q[Q_MEDIA], &l, &r))
        n += l == value;
    g_q[Q_MEDIA].waiting = 0;
    return n;
}

int main(void)
{
    int k;
    g_opt.wireless = 1;
    q_init(&g_q[Q_MEDIA], "media", RATE * 4, RATE / 4);
    s.type = 102;
    s.queue = Q_MEDIA;
    s.codec = CODEC_LPCM;
    s.rate = RATE;
    s.channels = 2;
    snprintf(s.audio_type, sizeof(s.audio_type), "media");
    remove(SKIP_FILE);

    /* nothing is dropped: the rest of the old track and all of the new one are played */
    audio_playing = 1;
    feed(OLD, 40);
    audio_media_skip();
    assert(g_q[Q_MEDIA].count == 40 * N && !g_quiet.on);
    feed(OLD, 30);
    feed(0, 3);      /* 64 ms */
    feed(NEW, 60);
    assert(g_look.at == 93 * N && g_look.run == 0);
    assert(drain(NEW) >= 60 * N - 2);

    /* "not playing" from the iPhone right after the key belongs to the track change */
    feed(OLD, 40);
    audio_media_skip();
    audio_set_playing(0);
    feed(NEW, 40);
    audio_set_playing(1);
    assert(drain(NEW) >= 40 * N - 2);

    /* later it is a pause, as before */
    feed(NEW, 10);
    g_skip_at -= 1000;
    audio_set_playing(0);
    assert(g_quiet.on == QUIET_PAUSE && g_q[Q_MEDIA].count == 0);
    feed(NEW, 5);
    assert(g_q[Q_MEDIA].count == 0);
    audio_set_playing(1);
    feed(NEW, 40);
    assert(drain(NEW) >= 40 * N - 2);

    /* the tuning file: what arrives in that time is ignored */
    {
        FILE* f = fopen(SKIP_FILE, "w");
        assert(f);
        fputs("300\n", f);
        fclose(f);
    }
    feed(OLD, 10);
    audio_media_skip();
    feed(OLD, 10);
    assert(g_q[Q_MEDIA].count == 0);
    sleep_ms(320);
    feed(NEW, 40);
    assert(drain(NEW) >= 40 * N - 2);
    remove(SKIP_FILE);

    /* the reports end while it plays, or while it is paused: from then on what arrives counts, not the last report */
    for (k = 0; k < 2; ++k) {
        audio_set_playing(k == 0);
        audio_reports_over();
        assert(audio_playing == -1 && !g_quiet.on);
        feed(OLD, 10);
        assert(audio_media_on());
        audio_media_pause();          /* the pause key */
        assert(!audio_media_on() && g_q[Q_MEDIA].count == 0);
        feed(OLD, 5);                 /* what the iPhone still sends */
        assert(g_q[Q_MEDIA].count == 0 && !audio_media_on());
        audio_media_resume();         /* so the next press plays: nothing of it is lost */
        feed(NEW, 40);
        assert(drain(NEW) >= 40 * N - 2);
        audio_media_pause();
        g_quiet.since -= 1501;        /* paused for longer, the iPhone sends silence: still a play key */
        feed(0, 5);
        g_media_loud -= 500;
        assert(!g_quiet.on && !audio_media_on());
        drain(0);
        audio_media_pause();
        audio_media_skip();           /* next right after a pause: heard from its start */
        feed(NEW, 40);
        assert(drain(NEW) >= 40 * N - 2);
    }
    /* another source chosen in iDrive, without reports: what goes on arriving stays unheard, also for long. After a second without
     * any, music is the iPhone playing again: heard from its start */
    assert(audio_playing == -1);
    feed(OLD, 10);
    quiet_start(QUIET_LEFT, "other source");
    feed(OLD, 10);
    g_quiet.since -= 30000;
    feed(OLD, 10);
    feed(0, 10);
    feed(OLD, 10);
    assert(g_quiet.on == QUIET_LEFT && g_q[Q_MEDIA].count == 0);
    g_media_loud -= 1001;
    feed(0, 10);
    assert(g_quiet.on == QUIET_LEFT && g_q[Q_MEDIA].count == 0);
    feed(NEW, 40);
    assert(!g_quiet.on && drain(NEW) >= 40 * N - 2);
    quiet_start(QUIET_LEFT, "other source");   /* the next key there: only the new track */
    feed(OLD, 10);
    audio_media_skip();
    feed(NEW, 40);
    assert(g_q[Q_MEDIA].count == 40 * N && drain(NEW) >= 40 * N - 2);
    audio_set_playing(1);             /* with reports they decide, as before */
    quiet_start(QUIET_LEFT, "other source");
    g_quiet.since -= 5000;
    g_media_loud -= 5000;
    feed(OLD, 10);
    assert(g_quiet.on == QUIET_LEFT && g_q[Q_MEDIA].count == 0);
    audio_set_playing(0);
    audio_set_playing(1);
    feed(NEW, 40);
    assert(!g_quiet.on && drain(NEW) >= 40 * N - 2);
    audio_reports_over();
    audio_set_playing(0);             /* the next phone's first report is no pause */
    assert(!g_quiet.on && !audio_media_on());
    printf("test_skip_host OK\n");
    return 0;
}

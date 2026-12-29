/* SPDX-License-Identifier: GPL-3.0-only
 * Host test (tests/test_carplay_host.sh, part sound): next / previous on the steering wheel with the real cp_audio.c. The new
 * track is played from its first sound, a track change is not taken for a pause, and the tuning file still works. */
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
    printf("test_skip_host OK\n");
    return 0;
}

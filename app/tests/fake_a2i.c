/* Host test stand-in for the car's liba2i_client.so (tests/test_carplay_sound_host.py): A2I_DIR gets what is played
 * (<endpoint>.pcm, at the speed of a real output, and a line per open and close in "log"); the microphones give a tone of
 * 440 Hz, 4 channels at 22050 Hz, whose level the file "mic" sets; the file "mic-refuse": the next open fails, "mic-lost":
 * the open one stops, "out-lost": the open output takes nothing any more, "out-refuse": none opens while it is there.
 * A2I_BROKEN=1: no output opens.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "cp_a2i.h"

struct h {
    struct a2i_config c;
    FILE* f;
    short b[8192];
    double due;
    unsigned at;
    int dead;
};
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}
static const char* in_path(const char* name)
{
    static char p[300];
    snprintf(p, sizeof(p), "%s/%s", getenv("A2I_DIR"), name);
    return p;
}
static FILE* in_dir(const char* name, const char* mode)
{
    char p[300];
    snprintf(p, sizeof(p), "%s/%s", getenv("A2I_DIR"), name);
    return fopen(p, mode);
}
static void note(const char* what, const struct h* h)
{
    FILE* f = in_dir("log", "a");
    fprintf(f, "%s %s\n", what, h->c.endpoint);
    fclose(f);
}
int A2I_Client_Open(void** out, const struct a2i_config* c)
{
    struct h* h;
    const int input = c->direction == 1;
    if ((!input && (getenv("A2I_BROKEN") || !access(in_path("out-refuse"), F_OK))) || c->buffer_bytes > sizeof(h->b))
        return 7;
    if (input && !unlink(in_path("mic-refuse")))   /* the car's phone program has it: not this time */
        return 7;
    if (input ? c->cookie != 0x0ABABABA || strcmp(c->endpoint, "/output_multich_0") || c->channels != 4 || c->rate != 22050
              : c->cookie != 0x05555555 || strcmp(c->endpoint, "input_stereo_3") || c->channels != 2 || c->rate != 48000)
        return 8;
    h = (struct h*)calloc(1, sizeof(*h));
    h->c = *c;
    if (!input) {
        char n[80];
        snprintf(n, sizeof(n), "%s.pcm", c->endpoint);
        h->f = in_dir(n, "a");
    }
    h->due = now();
    note("open", h);
    *out = h;
    return 0;
}
int A2I_Client_Close(void** p)
{
    struct h* h = (struct h*)*p;
    note("close", h);
    if (h->f)
        fclose(h->f);
    free(h);
    *p = 0;
    return 0;
}
int A2I_Client_Start(void* h) { (void)h; return 0; }
int A2I_Client_Stop(void* h) { (void)h; return 0; }
int A2I_Client_GetNotification(void* p)
{
    struct h* h = (struct h*)p;
    if (h->c.direction == 1 && !unlink(in_path("mic-lost")))   /* taken away: this one never gives anything again */
        h->dead = 1;
    return h->dead || now() < h->due;
}
int A2I_Client_GetBuffer(void* p, void** b, size_t* n)
{
    struct h* h = (struct h*)p;
    const unsigned frames = h->c.buffer_bytes / 2 / h->c.channels;
    *b = h->b;
    *n = h->c.buffer_bytes;
    if (h->c.direction == 1) {
        double level = 0;
        unsigned i, k;
        FILE* f = in_dir("mic", "r");
        if (f) {
            if (fscanf(f, "%lf", &level) != 1)
                level = 0;
            fclose(f);
        }
        for (i = 0; i < frames; ++i, ++h->at)
            for (k = 0; k < h->c.channels; ++k)
                h->b[i * h->c.channels + k] = (short)(level * sin(h->at * 2 * M_PI * 440 / h->c.rate));
        h->due += (double)frames / h->c.rate;
    }
    return 0;
}
int A2I_Client_Out_Write(void* p, const void* b, size_t n, uint32_t flags)
{
    struct h* h = (struct h*)p;
    const double t = now();
    (void)flags;
    if (!unlink(in_path("out-lost")))
        h->dead = 2;
    if (h->dead)
        return 5;
    fwrite(b, 1, n, h->f);
    fflush(h->f);
    if (h->due < t - 0.05)
        h->due = t;
    h->due += (double)(n / 2 / h->c.channels) / h->c.rate;
    return 0;
}
const char* A2I_Client_GetErrorDescription(int r) { (void)r; return "fake"; }

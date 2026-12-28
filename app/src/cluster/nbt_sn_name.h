/* SPDX-License-Identifier: GPL-3.0-only */
/* The street name on Waze's turn card (2026-12-20). Waze sends none, so it is read off
 * the picture like the arrow: the line of text under the distance that sn_read() has just found (sn_at), letter by letter against shapes drawn
 * from common fonts (nbt_sn_letters.h). Latin letters and digits, with the hooks, accents and dots of Croatian and German, and Cyrillic as
 * printed in Russia or with the letter forms of Bulgaria. A line is all in one of the three.
 * A wrong name is worse than none: unless every letter is clear, the whole name is left out. Never write a name into a log. */
#ifndef NBT_SN_NAME_H
#define NBT_SN_NAME_H
#include <stdio.h>
#include "nbt_screen_nav.h"
#include "nbt_sn_letters.h"

enum { SNN_W = 620, SNN_H = 150, SNN_MAXC = 400, SNN_MAXG = 48 };
/* a character's place in the tables: ASCII as it is, 128.. Dj dj ss and a quotation mark, then U+0400 to U+0491 */
enum { SNN_QUOTE = 131, SNN_CYR0 = 132, SNN_SLOTS = SNN_CYR0 + 0x92 };
enum { SNN_LAT = 1, SNN_RUS = 2, SNN_BUL = 4, SNN_ROM = 8 };   /* a shape's form (make_letters.py) */
#ifndef SNN_CLEAR
#define SNN_CLEAR 0.170f     /* a letter's difference from its shape: at most this */
#define SNN_MARGIN 0.040f    /* and the next other letter's at least so much more */
#define SNN_SPACE 0.34f      /* a gap from this on is a space, in capital heights */
#endif
#ifndef SNN_OTHER
#define SNN_OTHER 0.080f     /* a letter that fits the other script so much better: the line is not clear */
#endif
enum { SNN_NAME = 240 };      /* a name's bytes: two lines of Cyrillic */
struct snn_box { int x0, y0, x1, y1, n, g; };   /* x1, y1 included; n pixels; g the letter it belongs to */
struct snn_glyph { struct snn_box b, up; int ups, src, kind; float diff, margin; unsigned c; int next; };   /* src: whose ink it is (two letters may share a part) */
static struct {
    int w, h, nc, ng, base;
    float cap;
    uint8_t ink[SNN_W * SNN_H];
    uint16_t lab[SNN_W * SNN_H];
    int q[SNN_W * SNN_H];
    struct snn_box c[SNN_MAXC];
    struct snn_glyph g[SNN_MAXG];
    float d[SNN_MAXG][SNN_SLOTS], cells[SNN_MAXG][SNN_GW * SNN_GH];   /* per letter: the difference from each character, its picture */
    int form;   /* the line's: SNN_LAT, or SNN_RUS or SNN_BUL with SNN_ROM */
} snn;

/* the 4-connected parts of ink >= lim */
static int snn_label(int lim)
{
    const int w = snn.w, h = snn.h;
    memset(snn.lab, 0, sizeof(snn.lab));
    snn.nc = 0;
    for (int i = 0; i < w * h; ++i) {
        if (snn.ink[i] < lim || snn.lab[i])
            continue;
        if (snn.nc == SNN_MAXC)
            return 0;
        struct snn_box* c = &snn.c[snn.nc++];
        int n = 0;
        c->x0 = c->x1 = i % w;
        c->y0 = c->y1 = i / w;
        c->n = 0;
        c->g = -1;
        snn.lab[i] = (uint16_t)snn.nc;
        snn.q[n++] = i;
        while (n) {
            static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
            const int p = snn.q[--n], x = p % w, y = p / w;
            ++c->n;
            if (x < c->x0) c->x0 = x;
            if (x > c->x1) c->x1 = x;
            if (y < c->y0) c->y0 = y;
            if (y > c->y1) c->y1 = y;
            for (int k = 0; k < 4; ++k) {
                const int xx = x + dx[k], yy = y + dy[k];
                if (xx >= 0 && yy >= 0 && xx < w && yy < h && !snn.lab[yy * w + xx] && snn.ink[yy * w + xx] >= lim) {
                    snn.lab[yy * w + xx] = (uint16_t)snn.nc;
                    snn.q[n++] = yy * w + xx;
                }
            }
        }
    }
    return 1;
}

static void snn_join(struct snn_box* a, const struct snn_box* b)
{
    if (b->x0 < a->x0) a->x0 = b->x0;
    if (b->x1 > a->x1) a->x1 = b->x1;
    if (b->y0 < a->y0) a->y0 = b->y0;
    if (b->y1 > a->y1) a->y1 = b->y1;
    a->n += b->n;
}

/* the box under the distance as ink 0..255: what differs from the card's colour there, on the distance's side (dark or light) */
static int snn_ink(const uint8_t* y, int w, int h, int stride)
{
    const int lh = sn_at.y1 - sn_at.y0 + 1, x0 = (sn_at.ix0 < sn_at.x0 ? sn_at.ix0 : sn_at.x0) - lh, y0 = sn_at.y1 + 1 + lh / 8;
    const int bx = x0 > 0 ? x0 : 0, bw = w - bx < SNN_W ? w - bx : SNN_W, bh = h - y0 < lh * 9 / 2 ? h - y0 : lh * 9 / 2;
    int peak = 0;
    if (lh < 12 || bw < 4 * lh || bh < lh || bh > SNN_H)
        return 0;
    snn.w = bw;
    snn.h = bh;
    const uint8_t* s = y + y0 * stride + bx;
    for (int x = 0; x < bw; x += 8) {   /* the card's colour changes along it: the middle value around each 8 columns */
        int hist[256] = {0}, n = 0, v = 0, m = 0;
        for (int yy = 0; yy < bh; ++yy)
            for (int xx = x > 32 ? x - 32 : 0; xx < x + 40 && xx < bw; xx += 2, ++n)
                ++hist[s[yy * stride + xx]];
        while (v < 255 && (m += hist[v]) * 2 < n)
            ++v;
        for (int yy = 0; yy < bh; ++yy)
            for (int xx = x; xx < x + 8 && xx < bw; ++xx) {
                const int d = sn_at.dark ? v - s[yy * stride + xx] : s[yy * stride + xx] - v;
                snn.ink[yy * bw + xx] = (uint8_t)(d > 0 ? d : 0);
            }
    }
    for (int yy = 0; yy < bh; ++yy)   /* the turn's arrow may reach down beside the name */
        for (int xx = 0; xx < bw; ++xx)
            if (xx + bx >= sn_at.ix0 - 1 && xx + bx <= sn_at.ix1 + 1 && yy + y0 <= sn_at.iy1 + 1)
                snn.ink[yy * bw + xx] = 0;
    peak = sn_at.peak;
    return peak;
}

/* the first line of text from row y on: its rows; 0 if there is none */
static int snn_line(int from, int lh, int* top, int* bottom)
{
    int t = -1, b = -1;
    for (int again = 1; again;) {
        again = 0;
        for (int k = 0; k < snn.nc; ++k) {
            const struct snn_box* c = &snn.c[k];
            const int ch = c->y1 - c->y0 + 1, cw = c->x1 - c->x0 + 1;
            if (c->y0 < from || c->x0 == 0 || c->x1 == snn.w - 1 || c->y1 == snn.h - 1 || ch * 10 > lh * 15 || cw > lh * 3 || c->n < 3)
                continue;
            if (t < 0 || (c->y1 < t && t - c->y0 > lh * 13 / 10)) {   /* the topmost one with a letter's height */
                if (ch * 20 >= lh * 9) {
                    t = c->y0;
                    b = c->y1;
                    again = 1;
                }
            } else if (c->y0 <= b && c->y1 >= t && (c->y0 < t || c->y1 > b)) {
                if (c->y0 < t) t = c->y0;
                if (c->y1 > b) b = c->y1;
                again = 1;
            }
        }
    }
    if (t < 0 || b - t + 1 > lh * 2)
        return 0;
    *top = t;
    *bottom = b;
    return 1;
}

/* glyph g's body in SNN_GW x SNN_GH cells, 0..1 of its own strongest ink; other letters' ink left out */
static void snn_cells(const struct snn_glyph* g, float* out)
{
    const int x0 = g->b.x0, y0 = g->b.y0, w = g->b.x1 - x0 + 1, h = g->b.y1 - y0 + 1;
    float peak = 1;
    for (int cy = 0; cy < SNN_GH; ++cy)
        for (int cx = 0; cx < SNN_GW; ++cx) {
            const float l = (float)cx * w / SNN_GW, r = (float)(cx + 1) * w / SNN_GW, t = (float)cy * h / SNN_GH, b = (float)(cy + 1) * h / SNN_GH;
            float sum = 0;
            for (int yy = (int)t; yy < b && yy < h; ++yy) {
                const float fy = (yy + 1 < b ? yy + 1 : b) - (yy > t ? yy : t);
                for (int xx = (int)l; xx < r && xx < w; ++xx) {
                    const float fx = (xx + 1 < r ? xx + 1 : r) - (xx > l ? xx : l);
                    const int i = (y0 + yy) * snn.w + x0 + xx, k = snn.lab[i];
                    if (!k || snn.c[k - 1].g == g->src)
                        sum += fx * fy * snn.ink[i];
                }
            }
            out[cy * SNN_GW + cx] = sum / ((r - l) * (b - t));
            if (out[cy * SNN_GW + cx] > peak)
                peak = out[cy * SNN_GW + cx];
        }
    for (int i = 0; i < SNN_GW * SNN_GH; ++i)
        out[i] = out[i] / peak * 255;
}

/* what stands above a letter: '.' a dot, ':' two, 'v' a hook, '/' an accent, '\\' one that leans the other way, '?' not clear which */
static int snn_above(const struct snn_glyph* g)
{
    const int w = g->up.x1 - g->up.x0 + 1, h = g->up.y1 - g->up.y0 + 1;
    float c[2] = {0}, n[2] = {0}, s[2] = {0};
    if (g->ups >= 2)
        return ':';
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int i = (g->up.y0 + y) * snn.w + g->up.x0 + x, k = snn.lab[i], half = y * 2 + 1 < h ? 0 : 1;
                if (k && snn.c[k - 1].g != g->src)
                    continue;
                if (!pass) {
                    c[half] += (float)x * snn.ink[i];
                    n[half] += snn.ink[i];
                } else
                    s[half] += (x - c[half]) * (x - c[half]) * snn.ink[i];
            }
        if (!pass)
            for (int k = 0; k < 2; ++k)
                c[k] /= n[k] > 0 ? n[k] : 1;
    }
    const float lean = (c[0] - c[1]) / w, top = sqrtf(s[0] / (n[0] > 0 ? n[0] : 1)), low = sqrtf(s[1] / (n[1] > 0 ? n[1] : 1));
    if (lean > 0.16f)
        return '/';
    if (lean < -0.16f)
        return '\\';
    if (w * 10 >= h * 13 && top > low * 1.1f && fabsf(lean) < 0.08f)
        return 'v';
    if (w * 10 <= h * 13 && fabsf(lean) < 0.1f && fabsf(top - low) < 0.2f * top)
        return '.';
    return '?';
}

static int snn_cyr(unsigned c) { return c >= 0x400 && c < 0x492; }
static int snn_up(unsigned c) { return (c >= 'A' && c <= 'Z') || c == 0x110 || (snn_cyr(c) && (c < 0x430 || c == 0x490)); }
static int snn_low(unsigned c) { return (c >= 'a' && c <= 'z') || c == 0x131 || c == 0x237 || c == 0x111 || c == 0xdf || (snn_cyr(c) && c >= 0x430 && c != 0x490); }
static int snn_num(unsigned c) { return c >= '0' && c <= '9'; }

enum { SNN_LETTERS = 1, SNN_DIGITS = 2, SNN_CYRS = 4, SNN_ROMAN = 8, SNN_CYRLOW = 16 };   /* what a letter may be read as (marks: with letters of either script) */
static int snn_what(int slot)
{
    return slot >= SNN_CYR0 ? (snn_low(0x400u + (unsigned)(slot - SNN_CYR0)) ? SNN_CYRS | SNN_CYRLOW : SNN_CYRS) : snn_num((unsigned)slot) ? SNN_DIGITS : slot == 'I' || slot == 'V' || slot == 'X' ? SNN_LETTERS | SNN_ROMAN :
           slot >= 128 ? (slot == SNN_QUOTE ? SNN_CYRS : SNN_LETTERS) : snn_up((unsigned)slot) || snn_low((unsigned)slot) ? SNN_LETTERS : SNN_LETTERS | SNN_CYRS;
}

/* letter i against every shape of the forms in form, with a capital's height cap: snn.d[i]; least[]: the smallest difference in a Latin, a Russian,
 * a Bulgarian line. quick: only these three */
static void snn_shapes(int i, float cap, int form, float least[3], int quick)
{
    const struct snn_glyph* g = &snn.g[i];
    const float w = (g->b.x1 - g->b.x0 + 1) / cap, h = (g->b.y1 - g->b.y0 + 1) / cap, low = (snn.base - g->b.y1) / cap;
    float* best = snn.d[i];
    least[0] = least[1] = least[2] = 1;
    for (int k = 0; k < SNN_SLOTS; ++k)
        best[k] = 9;
    for (int k = 0; k < (int)(sizeof(snn_letters) / sizeof(*snn_letters)); ++k) {
        const struct snn_letter* l = &snn_letters[k];
        const int cyr = !(l->f & SNN_LAT);
        if (!(l->f & form))
            continue;
        const int slot = l->c < 128 ? l->c : cyr ? (l->c == 0x131 ? SNN_CYR0 + 0x56 : l->c == 0x237 ? SNN_CYR0 + 0x58 : l->c >= 0x2018 ? SNN_QUOTE : SNN_CYR0 + l->c - 0x400) :
                         l->c == 0x131 ? 'i' : l->c == 0x237 ? 'j' : l->c == 0x110 ? 128 : l->c == 0x111 ? 129 : 130;
        if (g->kind ? (cyr ? !strchr("\x18\x38\x13\x33\x1a\x3a\x15\x35\x06\x56\x58", slot - SNN_CYR0) || slot == SNN_CYR0 : slot > 127 || !strchr("ijSZCszcAOUaou", slot)) :
                      l->c == 0x131 || l->c == 0x237)   /* (the Cyrillic ones with a mark above: i g k e, the dotted i, j) */
            continue;
        const float dw = fabsf(w - l->w / 1000.0f), dh = fabsf(h - l->h / 1000.0f), dl = fabsf(low - l->low / 1000.0f);
        float d = 0.6f * (dw > 0.04f ? dw - 0.04f : 0) + 0.9f * (dh > 0.03f ? dh - 0.03f : 0) + 0.9f * (dl > 0.03f ? dl - 0.03f : 0);
        if (slot == 'q' || slot == 'Q' || slot == '&')   /* seldom in a street's name, and like g, O and 8 */
            d += 0.04f;
        if (cyr && strchr("\x2d\x4d\x04\x54\x05\x55\x91", slot - SNN_CYR0) && slot != SNN_CYR0)   /* E e of Russian, Ukrainian ie and g, Macedonian dz: seldom, and like z, s, e, g */
            d += 0.03f;
        const float now = !quick ? best[slot] : fmaxf(l->f & SNN_LAT ? least[0] : 0, fmaxf(l->f & SNN_RUS ? least[1] : 0, l->f & SNN_BUL ? least[2] : 0));
        if (d >= now)
            continue;
        float s = 0;
        const float most = (now - d) * (65025.0f * SNN_GW * SNN_GH) / 1.5f;
        for (int j = 0; j < SNN_GW * SNN_GH && s < most; j += SNN_GW)
            for (int x = 0; x < SNN_GW; ++x) {
                const float e = snn.cells[i][j + x] - l->g[j + x];
                s += e * e;
            }
        if (s >= most)
            continue;
        d += 1.5f * s / (65025.0f * SNN_GW * SNN_GH);
        if (d < best[slot])
            best[slot] = d;
        for (int f = 0; f < 3; ++f)
            if ((l->f & (1 << f)) && d < least[f])
                least[f] = d;
    }
}

static float snn_match(int i, float cap)
{
    float least[3];
    snn_shapes(i, cap, snn.form, least, 0);
    return snn.form & SNN_LAT ? least[0] : snn.form & SNN_RUS ? least[1] : least[2];
}

static int snn_alike(int a, int b)   /* told apart by their neighbours, not by their shape */
{
    if (a == SNN_CYR0 + 0x1e || b == SNN_CYR0 + 0x1e)   /* the Cyrillic O */
        return a == '0' || b == '0';
    return a < 128 && b < 128 && ((strchr("Il1", a) && strchr("Il1", b)) || (strchr("O0", a) && strchr("O0", b)));
}

#define SNN_AT(x, y) (cell[(y) * SNN_GW + (x)] / 255)
/* how much the stroke between two posts rises to the right: about 0 for the Cyrillic n, 0.35 and more for the i */
static float snn_slant(const float* cell)
{
    float v = 0;
    for (int y = 3; y < 6; ++y)
        v += (SNN_AT(7, y) + SNN_AT(8, y) - SNN_AT(3, y) - SNN_AT(4, y)) / 12;
    for (int y = 10; y < 13; ++y)
        v += (SNN_AT(3, y) + SNN_AT(4, y) - SNN_AT(7, y) - SNN_AT(8, y)) / 12;
    return v;
}

/* A and the Bulgarian capital l: a bar or none; i and n: a slanting stroke or a level one; 5 and 6: open or closed below at the left. Is it a (1), b (2), not clear (3); 0: another pair */
static int snn_stroke(const float* cell, int a, int b)
{
    float v = 0;
    int first;
    if ((a == 0x10 && b == 0x1b) || (a == 0x1b && b == 0x10)) {
        if (!(snn.form & SNN_BUL))
            return 0;
        for (int y = SNN_GH / 2; y < SNN_GH - 4; ++y)
            v = fmaxf(v, (SNN_AT(SNN_GW / 2 - 1, y) + SNN_AT(SNN_GW / 2, y)) / 2);
        first = v > 0.6f ? 0x10 : v < 0.35f ? 0x1b : 0;
        for (int y = SNN_GH - 4; y < SNN_GH - 1; ++y)   /* neither has one at the foot: D has */
            if (SNN_AT(SNN_GW / 2 - 1, y) + SNN_AT(SNN_GW / 2, y) > 0.8f)
                first = 0;
    } else if (snn.form & SNN_RUS && ((a == 0x38 && b == 0x3d) || (a == 0x3d && b == 0x38) || (a == 0x18 && b == 0x1d) || (a == 0x1d && b == 0x18))) {
        const int low = a > 0x30;   /* small ones or capitals */
        v = snn_slant(cell);
#ifdef SNN_SLANT
        SNN_SLANT
#endif
        first = v > 0.2f ? (low ? 0x38 : 0x18) : v < 0.1f ? (low ? 0x3d : 0x1d) : 0;
    } else if ((a == '5' && b == '6') || (a == '6' && b == '5')) {
        v = 1;
        for (int y = 8; y < 12; ++y)
            v = fminf(v, fmaxf(SNN_AT(0, y), fmaxf(SNN_AT(1, y), SNN_AT(2, y))));
#ifdef SNN_SLANT
        SNN_SLANT
#endif
        first = v > 0.6f ? '6' : v < 0.45f ? '5' : 0;
    } else
        return 0;
#undef SNN_AT
    return !first ? 3 : first == a ? 1 : 2;
}

/* letter i from its table: among the letters, the digits or both */
static void snn_pick(int i, int what)
{
    struct snn_glyph* g = &snn.g[i];
    const float* best = snn.d[i];
    float next = 9;
    int b1 = -1;
#define SNN_MAY(k) (best[k] < 9 && (what & snn_what(k)))
    for (int k = 1; k < SNN_SLOTS; ++k)
        if (SNN_MAY(k) && (b1 < 0 || best[k] < best[b1]))
            b1 = k;
    g->c = '?';
    g->diff = 9;
    g->margin = 0;
    if (b1 < 0)
        return;
    for (int k = 1; k < SNN_SLOTS; ++k)
        if (k != b1 && SNN_MAY(k) && !snn_alike(b1, k) && best[k] < next) {
            next = best[k];
            g->next = k;
        }
    g->diff = best[b1];
    g->margin = next - best[b1];
    /* two pairs that differ in one stroke: told apart by that, if no third letter is near */
    if (snn.form & SNN_RUS && !g->kind && b1 >= SNN_CYR0 && strchr("\x18\x1d\x38\x3d", b1 - SNN_CYR0) && b1 != SNN_CYR0 && best[2 * SNN_CYR0 + (b1 - SNN_CYR0 > 0x30 ? 0x75 : 0x35) - b1] < 9)
        g->next = 2 * SNN_CYR0 + (b1 - SNN_CYR0 > 0x30 ? 0x75 : 0x35) - b1;   /* i and n always */
    const int at = b1 >= SNN_CYR0 ? SNN_CYR0 : 0, pair = !g->kind && !(snn.form & SNN_LAT) && (g->next >= SNN_CYR0) == (at > 0) ? snn_stroke(snn.cells[i], b1 - at, g->next - at) : 0;
    if (pair) {
        const int other = g->next;
        next = 9;
        for (int k = 1; k < SNN_SLOTS; ++k)
            if (k != b1 && k != other && SNN_MAY(k) && best[k] < next)
                next = best[k];
        if (pair == 2)
            b1 = other;
        g->diff = best[b1];
        g->margin = pair == 3 ? 0 : next - best[b1] < 0.1f ? next - best[b1] : 0.1f;
    } else if (snn.form & SNN_BUL && (b1 == SNN_CYR0 + 0x1d || b1 == SNN_CYR0 + 0x3d) && snn_slant(snn.cells[i]) > 0.12f)
        g->margin = 0;
#undef SNN_MAY
    g->c = b1 < 128 ? (unsigned)b1 : b1 >= SNN_CYR0 ? 0x400u + (unsigned)(b1 - SNN_CYR0) : b1 == SNN_QUOTE ? 0x2018 : b1 == 128 ? 0x110 : b1 == 129 ? 0x111 : 0xdf;
    if (!g->kind)
        return;
    if (snn_cyr(g->c)) {
        const unsigned c = g->c, low = c >= 0x430 ? 0x20 : 0;
        g->c = c - low == 0x418 && g->kind != '/' && g->kind != '\\' && g->kind != ':' ? c + 1 :                 /* the short i */
               c - low == 0x415 && g->kind == ':' ? (low ? 0x451 : 0x401) :                                        /* yo */
               c == 0x456 || c == 0x406 ? (g->kind == ':' ? c + 1 : c == 0x456 && strchr(".?", g->kind) ? c : 0) : /* the Ukrainian ones */
               c == 0x458 && strchr(".?", g->kind) ? c :
               c - low == 0x413 && g->kind == '/' ? (low ? 0x453 : 0x403) : c - low == 0x41a && g->kind == '/' ? (low ? 0x45c : 0x40c) : 0;   /* Macedonian */
        if (!g->c) {
            g->c = '?';
            g->diff = 9;
        }
        return;
    }
    if (strchr("AOUaou", b1)) {
        if (g->kind != ':')
            g->diff = 9;                                                        /* a ring, an accent: not known here */
        g->c = b1 == 'A' ? 0xc4 : b1 == 'O' ? 0xd6 : b1 == 'U' ? 0xdc : b1 == 'a' ? 0xe4 : b1 == 'o' ? 0xf6 : 0xfc;
    } else if (!strchr("ij", b1)) {   /* (an i's dot is too small to tell its shape: its body does) */
        if (g->kind == '/' && strchr("szSZ", b1))
            g->diff = 9;                                                        /* s z with an accent: not Croatian */
        g->c = b1 == 'S' ? 0x160 : b1 == 's' ? 0x161 : b1 == 'Z' ? 0x17d : b1 == 'z' ? 0x17e : g->kind == '/' ? (b1 == 'C' ? 0x106 : 0x107) :
               g->kind == 'v' ? (b1 == 'C' ? 0x10c : 0x10d) : (unsigned)b1;   /* which one is not clear: plain c */
    }
}

/* the part x0..x1 of glyph g as a glyph of its own, its box drawn tight; 0: empty */
static int snn_piece(const struct snn_glyph* g, int x0, int x1, int lim, struct snn_glyph* o)
{
    *o = *g;
    o->up.n = o->ups = o->kind = 0;
    o->b.x0 = x1;
    o->b.x1 = x0;
    o->b.y0 = g->b.y1;
    o->b.y1 = g->b.y0;
    for (int y = g->b.y0; y <= g->b.y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const int k = snn.lab[y * snn.w + x];
            if (!k || snn.c[k - 1].g != g->src || snn.ink[y * snn.w + x] < lim)
                continue;
            if (x < o->b.x0) o->b.x0 = x;
            if (x > o->b.x1) o->b.x1 = x;
            if (y < o->b.y0) o->b.y0 = y;
            if (y > o->b.y1) o->b.y1 = y;
        }
    return o->b.x1 > o->b.x0 && o->b.y1 > o->b.y0;
}

/* a part that looks like no letter may be two that touch ("rt"): cut where its columns hold the least ink, if both halves are clear then */
static int snn_split(int i, float cap, int lim)
{
    const struct snn_glyph was = snn.g[i];
    const int w = was.b.x1 - was.b.x0 + 1;
    int done[3] = {-9, -9, -9}, at = -1;
    float bestsum = 9;
    if (snn.ng == SNN_MAXG || was.up.n || w < cap * 0.5f)
        return 0;
    for (int t = 0; t < 3; ++t) {
        int x = -1, least = 1 << 30;
        for (int xx = was.b.x0 + 3; xx <= was.b.x1 - 3; ++xx) {
            int sum = 0;
            if (abs(xx - done[0]) < 2 || abs(xx - done[1]) < 2)
                continue;
            for (int y = was.b.y0; y <= was.b.y1; ++y)
                if (snn.lab[y * snn.w + xx] && snn.c[snn.lab[y * snn.w + xx] - 1].g == was.src)
                    sum += snn.ink[y * snn.w + xx];
            if (sum < least) {
                least = sum;
                x = xx;
            }
        }
        if (x < 0)
            break;
        done[t] = x;
        float sum = 0;
        int ok = 1;
        for (int half = 0; half < 2 && ok; ++half) {
            ok = snn_piece(&was, half ? x + 1 : was.b.x0, half ? was.b.x1 : x, lim, &snn.g[i]);
            if (ok) {
                snn_cells(&snn.g[i], snn.cells[i]);
                snn_match(i, cap);
                snn_pick(i, snn.form & SNN_LAT ? SNN_LETTERS : SNN_CYRS);
                ok = snn.g[i].diff < 0.12f && snn.g[i].margin >= SNN_MARGIN;
                sum += snn.g[i].diff;
            }
        }
        if (ok && sum < bestsum) {
            bestsum = sum;
            at = x;
        }
    }
    snn.g[i] = was;
    if (at < 0) {
        snn_cells(&was, snn.cells[i]);
        snn_match(i, cap);
        return 0;
    }
    memmove(&snn.g[i + 1], &snn.g[i], sizeof(snn.g[0]) * (size_t)(snn.ng - i));
    memmove(&snn.d[i + 1], &snn.d[i], sizeof(snn.d[0]) * (size_t)(snn.ng - i));
    memmove(&snn.cells[i + 1], &snn.cells[i], sizeof(snn.cells[0]) * (size_t)(snn.ng - i));
    ++snn.ng;
    for (int half = 0; half < 2; ++half) {
        snn_piece(&was, half ? at + 1 : was.b.x0, half ? was.b.x1 : at, lim, &snn.g[i + half]);
        snn_cells(&snn.g[i + half], snn.cells[i + half]);
        snn_match(i + half, cap);
    }
    return 1;
}

/* a thin upright part after a soft sign is the second half of the one letter that has two (Ы ы); the letters that are left */
static int snn_yery(float cap)
{
    struct snn_glyph* g = snn.g;
    for (int i = 0; i + 1 < snn.ng; ++i) {
        const struct snn_box *a = &g[i].b, *b = &g[i + 1].b;
        const float* d = snn.d[i];
        const int n = b->x1 - b->x0 + 1;
        if (g[i].kind || g[i + 1].kind || n * 10 > cap * 3 || b->n * 10 < n * (b->y1 - b->y0 + 1) * 8 || abs(a->y0 - b->y0) > 1 || abs(a->y1 - b->y1) > 1 ||
            b->x0 - a->x1 - 1 > cap * 0.25f || (d[SNN_CYR0 + 0x2c] > 0.15f && d[SNN_CYR0 + 0x4c] > 0.15f))
            continue;
        for (int k = 0; k < snn.nc; ++k)
            if (snn.c[k].g == g[i + 1].src)
                snn.c[k].g = g[i].src;
        snn_join(&g[i].b, b);
        memmove(&g[i + 1], &g[i + 2], sizeof(*g) * (size_t)(snn.ng - i - 2));
        --snn.ng;
        for (int k = i; k < snn.ng; ++k) {
            snn_cells(&g[k], snn.cells[k]);
            snn_match(k, cap);
        }
    }
    return snn.ng;
}

/* Cyrillic: what the words of the line are; sp[i]: a space before letter i. 0: not clear */
static int snn_words(int* sp, int ng)
{
    struct snn_glyph* g = snn.g;
    char quote[SNN_MAXG] = {0};
#define SNN_MARK(c) ((c) == 0x2018 || ((c) < 128 && strchr(".,-/()'&", (int)(c))))
    for (int i = 0; i < ng; ++i)
        snn_pick(i, SNN_CYRS | SNN_DIGITS);
    for (int i = 0; i < ng; ++i) {   /* quotation marks: two small ones side by side, below or high up */
        const struct snn_box *m = &g[i].b, *n = i + 1 < ng ? &g[i + 1].b : 0, *p = i ? &g[i - 1].b : 0;
        const float cap = snn.cap;
#define SNN_HIGH(b) ((b)->y1 < snn.base - 0.5f * cap && (b)->y1 - (b)->y0 < 0.5f * cap && (b)->x1 - (b)->x0 < 0.35f * cap)
#define SNN_DEEP(b) ((b)->y0 > snn.base - 0.35f * cap && (b)->y1 > snn.base + 0.08f * cap && (b)->x1 - (b)->x0 < 0.35f * cap)
        if ((SNN_HIGH(m) && ((n && SNN_HIGH(n)) || (p && SNN_HIGH(p)))) || (SNN_DEEP(m) && ((n && SNN_DEEP(n)) || (p && SNN_DEEP(p))))) {
            quote[i] = SNN_HIGH(m) ? 2 : 1;
            g[i].c = 0x2018;
        }
#undef SNN_HIGH
#undef SNN_DEEP
    }
    for (int a = 0, e; a < ng; a = e) {   /* a part: letters and digits between spaces, points, hyphens */
        char rom[8] = "";
        int small = 0, roman = 1, digits = 1;
        e = a + 1;
        if (SNN_MARK(g[a].c))
            continue;
        while (e < ng && !sp[e] && !SNN_MARK(g[e].c))
            ++e;
        const int n = e - a, alone = (a == 0 || sp[a]) && (e == ng || sp[e]), counts = e + 1 < ng && !sp[e] && g[e].c == '-' && !sp[e + 1] && snn_low(g[e + 1].c);   /* 6-ti */
        for (int i = a; i < e; ++i) {
            const struct snn_glyph any = g[i];
            small += snn_low(any.c);
            snn_pick(i, SNN_DIGITS);
            digits &= g[i].diff <= SNN_CLEAR && g[i].diff < any.diff + 0.06f;
            snn_pick(i, SNN_ROMAN);
            roman &= n < 5 && g[i].diff <= SNN_CLEAR && g[i].diff < any.diff + (any.c == 0x406 ? 0.06f : 0.02f);
            if (n < 5)
                rom[i - a] = (char)g[i].c;
            g[i] = any;
        }
        if (roman && strstr(" I II III IV V VI VII VIII IX XI XII XIII XIV XV ", rom)) {   /* Boris III; a lone X is a letter; 1 and 11 look alike: the 1's flag decides */
            int bars = 0, ones = 0;
            for (int i = a; i < e; ++i)
                if (rom[i - a] == 'I') {
                    ++bars;
                    ones += snn.d[i]['1'] < snn.d[i]['I'] - 0.015f ? 1 : snn.d[i]['1'] < snn.d[i]['I'] + 0.015f ? 99 : 0;
                }
            if (!ones) {
                for (int i = a; i < e; ++i)
                    snn_pick(i, SNN_ROMAN);
                continue;
            }
            if (ones != bars || bars != n)
                return 0;
            digits = 1;
        }
        if (alone && n == 1 && !digits && snn_low(g[a].c) && !strchr("\x30\x32\x35\x38\x3a\x3e\x41\x43\x4f\x56", (int)(g[a].c & 0x7f)))   /* no word: a v e i k o s u ya, the dotted i are */
            return 0;
        if (alone && n == 1 && (g[a].c == 0x417 || g[a].c == 0x437)) {   /* 3 March: alone it is no letter */
            snn_pick(a, SNN_DIGITS);
            continue;
        }
        if (n == 2 && g[a + 1].c == 0x431 && g[a].c > 0x400 && g[a].c < 0x420 && strchr("\x10\x12\x15\x1a\x1c", (int)(g[a].c - 0x400))) {   /* A6, E6: no word */
            snn_pick(a + 1, SNN_DIGITS);
            continue;
        }
        if (n > 1 && small * 2 >= n) {
            for (int i = a; i < e; ++i)   /* a capital stands at the beginning only */
                snn_pick(i, i == a ? SNN_CYRS : SNN_CYRLOW);
            if (g[a].c == 0x44c || g[a].c == 0x44b || g[a].c == 0x42c || g[a].c == 0x42b)   /* no word begins with these */
                return 0;
        } else if (digits && (n > 1 || counts || alone)) {
            for (int i = a; i < e; ++i) {
                snn_pick(i, SNN_DIGITS);
                if (g[i].margin < 0.045f + 0.6f * (g[i].diff > 0.09f ? g[i].diff - 0.09f : 0))   /* a wrong number looks as good as a right one */
                    return 0;
            }
        } else {
            int num = 0;
            for (int i = a; i < e; ++i)
                num += snn_num(g[i].c) && g[i].c != '0';
            for (int i = a; i < e; ++i) {   /* a block's 6b, A1, NDK */
                if (g[i].margin < 0.07f && (snn_num(g[i].c) || snn_num((unsigned)g[i].next)))
                    return 0;
                if (g[i].c == '0' || g[i].c == 0x41e)
                    g[i].c = num ? '0' : 0x41e;
            }
        }
    }
#undef SNN_MARK
    for (int i = 0; i < ng; ++i)
        if (quote[i]) {   /* left out, as Google's are; a word begins after one below, ends before one high up */
            g[i].diff = 0;
            g[i].margin = 1;
            sp[i] = i && quote[i] == 1 && quote[i - 1] != 1;
            if (quote[i] == 1 || (i && quote[i - 1] == 2 && i + 1 < ng && !quote[i + 1]))
                sp[i + 1] = quote[i] == 2;
        }
    return 1;
}

static int snn_put(char* out, int n, int max, unsigned c)
{
    if (c < 0x80 && n + 1 < max)
        out[n++] = (char)c;
    else if (c >= 0x80 && n + 2 < max) {
        out[n++] = (char)(0xc0 | c >> 6);
        out[n++] = (char)(0x80 | (c & 63));
    }
    return n;
}

/* the line of text in rows top..bottom -> added to out; its letters' number, or 0 when one of them is not clear */
static int snn_read_line(int top, int bottom, int lh, int lim, char* out, int* len, int max, int* x0, int* cyr)
{
    struct snn_glyph* g = snn.g;
    int ng = 0, lows[SNN_MAXG];
    for (int k = 0; k < snn.nc; ++k)
        snn.c[k].g = -1;
    snn.ng = 0;
    /* the bodies, the tallest parts first; what overlaps one from above belongs to it */
    for (;;) {
        int b = -1;
        for (int k = 0; k < snn.nc; ++k) {
            const struct snn_box* c = &snn.c[k];
            if (c->g == -1 && c->n >= 3 && c->y0 >= top && c->y1 <= bottom && c->x0 > 0 && c->x1 < snn.w - 1 &&
                (b < 0 || c->y1 - c->y0 > snn.c[b].y1 - snn.c[b].y0 || (c->y1 - c->y0 == snn.c[b].y1 - snn.c[b].y0 && c->n > snn.c[b].n)))
                b = k;
        }
        if (b < 0)
            break;
        struct snn_box* c = &snn.c[b];
        int to = -1;
        for (int i = 0; i < ng && to < 0; ++i) {
            const struct snn_box* o = &g[i].b;
            const int ov = (o->x1 < c->x1 ? o->x1 : c->x1) - (o->x0 > c->x0 ? o->x0 : c->x0) + 1, cw = c->x1 - c->x0 + 1, ow = o->x1 - o->x0 + 1;
            if (ov * 2 > (cw < ow ? cw : ow) && c->y1 <= o->y0 + 1)
                to = i;
        }
        if (to >= 0) {
            c->g = to;
            if (g[to].up.n)
                snn_join(&g[to].up, c);
            else
                g[to].up = *c;
            ++g[to].ups;
        } else {
            if (ng == SNN_MAXG)
                return 0;
            memset(&g[ng], 0, sizeof(g[ng]));
            g[ng].b = *c;
            g[ng].src = ng;
            c->g = ng++;
        }
    }
    for (int i = 1; i < ng; ++i)   /* from left to right */
        for (int j = i; j > 0 && g[j].b.x0 < g[j - 1].b.x0; --j) {
            const struct snn_glyph t = g[j];
            g[j] = g[j - 1];
            g[j - 1] = t;
        }
    for (int i = 0; i + 2 < ng; ++i) {   /* two dots wider than the thin letter under them (the Ukrainian yi) */
        struct snn_box *a = &g[i].b, *m = &g[i + 1].b, *b = &g[i + 2].b;
        if (g[i + 1].up.n || (a->y1 - a->y0) * 3 > lh || (b->y1 - b->y0) * 3 > lh || a->y1 >= m->y0 || b->y1 >= m->y0 || (m->x1 - m->x0) * 3 > lh || b->x0 - a->x1 > lh / 2)
            continue;
        for (int k = 0; k < snn.nc; ++k)
            if (snn.c[k].g == g[i].src || snn.c[k].g == g[i + 2].src)
                snn.c[k].g = g[i + 1].src;
        g[i + 1].up = *a;
        snn_join(&g[i + 1].up, b);
        g[i + 1].ups = 2;
        g[i] = g[i + 1];
        ng -= 2;
        memmove(&g[i + 1], &g[i + 3], sizeof(*g) * (size_t)(ng - i - 1));
    }
    for (int i = 1; i < ng; ++i)   /* the line ends at a wide gap */
        if (g[i].b.x0 - g[i - 1].b.x1 > lh)
            ng = i;
    if (ng < 2)
        return 0;
    for (int k = 0; k < snn.nc; ++k) {   /* something else between the letters: one that was not taken may be missing */
        const struct snn_box* c = &snn.c[k];
        if (c->g == -1 && c->n > 6 && c->x1 >= g[0].b.x0 && c->x0 <= g[ng - 1].b.x1 + lh / 2 && c->y1 >= top && c->y0 <= bottom && c->y0 >= top - lh / 4)
            return 0;
    }
    snn.ng = ng;
    for (int i = 0; i < ng; ++i)
        lows[i] = g[i].b.y1;
    for (int i = 1; i < ng; ++i)
        for (int j = i; j > 0 && lows[j] < lows[j - 1]; --j) {
            const int t = lows[j];
            lows[j] = lows[j - 1];
            lows[j - 1] = t;
        }
    snn.base = lows[ng / 2];
    for (int i = 0; i < ng; ++i) {
        snn_cells(&g[i], snn.cells[i]);
        g[i].kind = g[i].up.n ? snn_above(&g[i]) : 0;
    }
    /* a capital's height: the first letter's or the tallest one's, whichever fits the shapes best */
    float caps[4];
    int tall = 0;
    for (int i = 0; i < ng; ++i)
        if (snn.base - g[i].b.y0 + 1 > tall)
            tall = snn.base - g[i].b.y0 + 1;
    caps[0] = (float)(snn.base - g[0].b.y0 + 1);
    caps[1] = (float)tall;
    caps[2] = tall - 1.0f;
    caps[3] = tall - 2.0f;
    /* and whether the line is Latin or Cyrillic: the one whose shapes fit best */
    float fits[3] = {1e9f, 1e9f, 1e9f}, at[3] = {0}, least[SNN_MAXG][3][3], latin = 0, cyril = 0, odd[3] = {0};
    for (int k = 0; k < 4; ++k) {
        float sum[3] = {0};
        if (caps[k] < 9 || caps[k] * 4 < tall * 3 || (k && caps[k] == caps[0]))
            continue;
        for (int i = 0; i < ng; ++i) {
            snn_shapes(i, caps[k], SNN_LAT | SNN_RUS | SNN_BUL, least[0][0], 1);
            for (int f = 0; f < 3; ++f)
                sum[f] += least[0][0][f];
        }
        for (int f = 0; f < 3; ++f)
            if (sum[f] < fits[f]) {
                fits[f] = sum[f];
                at[f] = caps[k];
            }
    }
    if (fits[0] >= 1e9f)
        return 0;
    for (int i = 0; i < ng; ++i) {
        for (int f = 2; f >= 0; --f)
            snn_shapes(i, at[f], SNN_LAT | SNN_RUS | SNN_BUL, least[i][f], f > 0);
        const float one = least[i][0][0] < least[i][1][1] ? least[i][0][0] : least[i][1][1], any = one < least[i][2][2] ? one : least[i][2][2];
        for (int f = 1; f < 3; ++f)   /* the letter that speaks most against this form of Cyrillic */
            if (least[i][f][f] - any > odd[f])
                odd[f] = least[i][f][f] - any;
    }
    const int c = odd[1] < odd[2] || (odd[1] == odd[2] && fits[1] < fits[2]) ? 1 : 2;
    int not_latin = 0, not_form = 0;
    for (int i = 0; i < ng; ++i) {
        not_form += least[i][c][c] - least[i][3 - c][3 - c] > 0.06f;   /* more like a letter of the other Cyrillic form */
        const float e = least[i][0][0] - least[i][c][c];   /* above 0: more like a Cyrillic letter than like any Latin one */
        if (e > cyril) cyril = e;
        if (-e > latin && !(snn.d[i]['V'] < 0.1f || snn.d[i]['I'] < 0.1f)) latin = -e;
        not_latin += e > SNN_OTHER;
    }
    *cyr = fits[c] < fits[0] ? cyril >= 0.04f || (*cyr && latin < 0.04f) : *cyr && latin < 0.04f;   /* letters that both have look the same: as the line before */
#ifdef SNN_WHY
    SNN_WHY
#endif
    if (!*cyr && ng > 3 && snn.d[0]['r'] < 0.12f && snn.d[1]['p'] < 0.12f && snn.d[2]['.'] < 0.2f)   /* "gr.", a town in Bulgarian, not "rp." */
        return 0;
    if (!*cyr && latin < 0.04f && cyril > 0.02f)   /* no letter that only Latin has, and one that is rather Cyrillic */
        return 0;
    if (*cyr ? latin > SNN_OTHER || not_form : not_latin)   /* one letter says otherwise: not clear */
        return 0;
    snn.form = !*cyr ? SNN_LAT : c == 1 ? SNN_RUS | SNN_ROM : SNN_BUL | SNN_ROM;
    snn.cap = at[*cyr ? c : 0];
    for (int i = 0; i < ng; ++i)
        snn_match(i, snn.cap);
    if (*cyr)
        snn_yery(snn.cap);
    for (int i = 0; i < snn.ng; ++i)
        if (snn_match(i, snn.cap) > 0.11f && snn_split(i, snn.cap, lim))
            ++i;
    ng = snn.ng;
    *x0 = g[0].b.x0;
    /* the words: a space is about 0.5 of a capital's height wide, between letters it is 0.1 to 0.25 */
    int sp[SNN_MAXG + 1] = {1};
    for (int i = 0; i < ng; ++i)
        snn_pick(i, *cyr ? SNN_CYRS | SNN_DIGITS : SNN_LETTERS | SNN_DIGITS);
    for (int i = 1; i < ng; ++i) {   /* figures are all as wide as a 0: more room around a 1; a point stands close */
        const float gap = (g[i].b.x0 - g[i - 1].b.x1 - 1) / snn.cap;
#define SNN_FIGURE(c) ((c) < 128 && strchr("0123456789IlO", (int)(c)))
        const unsigned q = i + 1 < ng ? g[i + 1].c : 0;
        const int fig = *cyr && snn_num(g[i - 1].c) && (g[i].c == 0x417 || g[i].c == 0x437 || g[i].c == 0x431) &&   /* 13: a 3 and a 6 look like letters */
                        (i + 1 == ng || !(q > 0x400) || (g[i + 1].b.x0 - g[i].b.x1 - 1) / snn.cap > SNN_SPACE - 0.022f);
        if (*cyr && !fig && gap > SNN_SPACE - 0.055f && gap <= SNN_SPACE - 0.022f && g[i].c > 0x400 && g[i - 1].c > 0x400)   /* a space or none: not clear */
            return 0;
        sp[i] = gap > (fig || g[i].c == '.' || g[i].c == ',' || (SNN_FIGURE(g[i].c) && SNN_FIGURE(g[i - 1].c)) ? SNN_SPACE + 0.12f :
                       !*cyr ? SNN_SPACE : g[i - 1].c == '.' ? SNN_SPACE - 0.06f : SNN_SPACE - 0.022f);
#undef SNN_FIGURE
    }
    sp[ng] = 1;
    if (*cyr && !snn_words(sp, ng))
        return 0;
    for (int i = 2; *cyr && i + 1 < ng; ++i)
        if (g[i - 2].c == 0x436 && g[i - 1].c == '.' && g[i].c == 0x43a && g[i + 1].c == '.')   /* the Bulgarian housing estate's two letters stand close */
            sp[i] = 0;
    for (int a = 0, e; a < ng && !*cyr; a = e) {   /* each word: of small letters (then a 5 is an S), or with capitals and digits (then more care) */
        int small = 0, num = 0, bars = 0;
        for (e = a + 1; !sp[e]; ++e)
            ;
        for (int i = a; i < e; ++i) {
            snn_pick(i, SNN_LETTERS | SNN_DIGITS);
            small += snn_low(g[i].c) || g[i].c > 0xdf;
            num += snn_num(g[i].c) && g[i].c != '1' && g[i].c != '0';
            bars += i > a && (g[i].c == '1' || g[i].c == 'I');
        }
        int road = num > 0 && !small && e - a > 1;   /* E65, 1990.: after the first one only figures and what looks like them */
        for (int i = a + 1; i < e; ++i)
            road &= g[i].c < 128 && (strchr("0123456789OISBZG", (int)g[i].c) || (g[i].c == '.' && i == e - 1));
        if (e - a == 2 && g[e - 1].c == '.' && e < ng && (strchr("Il1", g[e].c < 128 ? (int)g[e].c : 'x') ? e + 1 < ng && (g[e + 1].c == 'i' || g[e + 1].c == 'j') : snn_low(g[e].c)))   /* 8. March: a figure before a small letter */
            snn_pick(a, SNN_DIGITS);
        for (int i = a + 1; i < e && road; ++i)
            if (g[i].c != '.')
                snn_pick(i, SNN_DIGITS);
        const int dot = e - a == 3 && g[e - 1].c == '.' && snn_up(g[a].c) && g[a].c != 'I' && g[a].c != 'O' && strchr("Il1", g[a + 1].c < 128 ? (int)g[a + 1].c : 'x');   /* Ul. */
        const int word = (small * 2 >= e - a || (small > 1 && !num && small * 2 >= e - a - bars) || dot) && e - a > 1;   /* Allee */
        if (!word && small && bars && !num)   /* Alle or A11e */
            return 0;
        for (int i = a; i < e; ++i) {
            if (word)
                snn_pick(i, SNN_LETTERS);
            else if (g[i].margin < 0.07f && strchr(".,-/()'", g[i].c < 128 ? (int)g[i].c : 'x') == 0)
                return 0;
            const unsigned p = i > a ? g[i - 1].c : 0;
            if (g[i].c == 0xdf && i == a)   /* no word begins with it */
                return 0;
            const int first = !p || (p < 128 && strchr(".-/('", (int)p));
            if (word && first && i + 1 < e && (g[i].c == 'I' || g[i].c == 'l' || g[i].c == '1')) {
                /* the two look alike: Ilica, Ivana; 22. lipnja, Put ljubavi; but Ion or luka: only a name's first word is surely with a capital */
                const unsigned q = g[i + 1].c;
                const int vowel = (q < 128 && strchr("aeou", (int)q)) || (q >= 0xe0 && q < 0x100 && q != 0xe7 && q != 0xf0 && q != 0xf1);
                const int small_word = i == a && q < 128 && ((e - a == 2 && strchr("aeo", (int)q)) || (e - a == 3 && strchr("aeo", (int)q) && g[a + 2].c == 's'));   /* la, le, lo, las, les, los */
                const int luka = q == 'u' && i + 2 < e && g[i + 2].c == 'k';
                if (vowel && !small_word && !luka && (i > 0 || *len))
                    return 0;
                g[i].c = q == 'i' || q == 'j' || luka || (small_word && (i > 0 || *len)) ? 'l' : 'I';
            } else if (g[i].c == 'I' || g[i].c == 'l' || g[i].c == '1')
                g[i].c = word ? (first ? 'I' : 'l') : num || (p && !first && !strchr("IVX", p < 128 ? (int)p : 'x')) ? '1' : 'I';   /* Ilica; A1, 101; II, IV */
            else if (g[i].c == 'O' || g[i].c == '0')
                g[i].c = !word && (num || (p && !first)) ? '0' : 'O';
        }
        int only = !word, zero = 0;   /* 10, 101.: only ones and zeros */
        for (int i = a; i < e; ++i) {
            only &= g[i].c < 128 && strchr("IO01.", (int)g[i].c) != 0;
            zero |= g[i].c == 'O' || g[i].c == '0';
        }
        if (only && a > 0 && sp[a - 1] && snn_up(g[a - 1].c))   /* A 1, B 11 */
            zero = 1;
        for (int i = a; i < e && only && zero && (e - a > 1 || g[a].c == 'I' || g[a].c == '1'); ++i)
            g[i].c = g[i].c == 'I' ? '1' : g[i].c == 'O' ? '0' : g[i].c;
    }
    if (*len)
        *len = snn_put(out, *len, max, ' ');
    int big = 0, other = 0;
    for (int i = 0; i < ng; ++i) {
        if ((g[i].diff > SNN_CLEAR && !(g[i].c == '.' && g[i].diff < 0.26f && g[i].margin > 0.15f)) || g[i].margin < SNN_MARGIN)   /* (a point is a few pixels) */
            return 0;
        if (!*cyr && g[i].margin < 0.09f && g[i].diff > 0.07f && g[i].c == 'D')   /* without its bar the Croatian D-stroke is a D */
            return 0;
        if (((g[i].c == '5' && g[i].next == '6') || (g[i].c == '6' && g[i].next == '5')) && snn_stroke(snn.cells[i], (int)g[i].c, g[i].next) != 1)   /* open or closed? */
            return 0;
        if (g[i].c == '0' && (!i || sp[i]) && i + 1 < ng)   /* no number begins with it: this was a D */
            return 0;
        if (!*cyr && g[i].c == 0xdf && latin < 0.04f)   /* no letter that only Latin has: this may be the Bulgarian v */
            return 0;
        if (*cyr && g[i].c == 0x44c) {   /* the soft sign: in Bulgarian only before an o, never after g k h */
            const unsigned p = i && !sp[i] ? g[i - 1].c : 0, q = sp[i + 1] ? 0 : g[i + 1].c;
            if (p == 0x433 || p == 0x43a || p == 0x445)
                return 0;
            if (snn.form & SNN_BUL && q != 0x43e) {
                if (g[i].next != SNN_CYR0 + 0x4a)
                    return 0;
                g[i].c = 0x44a;
            }
        }
        if (*cyr && g[i].margin < 0.09f && (g[i].c == 0x414 || g[i].c == 0x41b) && (g[i].next == SNN_CYR0 + 0x14 || g[i].next == SNN_CYR0 + 0x1b))   /* D and the Bulgarian L */
            return 0;
        if (g[i].diff > 0.11f && g[i].c != '.' && g[i].margin < SNN_MARGIN + (g[i].diff - 0.11f))   /* a letter that fits badly must be further from the next */
            return 0;
        if (!sp[i] && (snn_low(g[i - 1].c) || (g[i - 1].c > 0xdf && g[i - 1].c < 0x400)) && (snn_up(g[i].c) || snn_num(g[i].c)))   /* "aB": one of them is wrong */
            return 0;
        if (!*cyr && i && i + 1 < ng && !sp[i] && !sp[i + 1] && snn_up(g[i - 1].c) && snn_up(g[i].c) && snn_low(g[i + 1].c))   /* "EBp": the same */
            return 0;
        if (!sp[i] && (g[i].b.x0 - g[i - 1].b.x1 - 1) < 0.1f * snn.cap &&   /* a broken d is not cl, a broken m not rn */
            ((g[i - 1].c == 'c' && g[i].c == 'l') || (g[i - 1].c == 'r' && (g[i].c == 'n' || g[i].c == 'r' || g[i].c == 'm'))))
            return 0;
        if (g[i].c == '-' && i && i + 1 < ng && (g[i - 1].c == 'I' || g[i - 1].c == 0x406) && (g[i + 1].c == 'I' || g[i + 1].c == 0x406 || g[i + 1].c == 'l'))   /* a broken H */
            return 0;
        if (i && sp[i])
            *len = snn_put(out, *len, max, ' ');
        if (*cyr && g[i].c == ',' && !sp[i + 1])   /* a comma stands before a space: not clear */
            return 0;
        big += snn_up(g[i].c);
        other += snn_low(g[i].c) || (g[i].c > 0x400 && strchr("\x10\x11\x15\x20\x23\x24", (int)(g[i].c - 0x400)));   /* A B E R U F: no small letter looks like them */
        if (g[i].c == 0x2018)
            continue;
        unsigned c = g[i].c;
        if (*cyr && i + 1 < ng && snn_num(g[i + 1].c) && (!i || sp[i])) {   /* a road's number, A1 or E79, is always sent in Latin letters: the cluster looks for them */
            static const char from[] = "\x10\x12\x15\x1a\x1c", to[] = "ABEKM";
            const char* k = c > 0x400 && c < 0x430 ? strchr(from, (int)(c - 0x400)) : 0;
            c = k ? (unsigned)to[k - from] : c;
        }
        *len = snn_put(out, *len, max, c);
    }
    if (*cyr && big > 3 && !other)   /* small letters look like the capitals: which they are is not clear */
        return 0;
    if (*len + 2 >= max)
        return 0;
    out[*len] = 0;
    return ng;
}

/* the name in snn.ink, with a letter's ink from lim on; 0: none, or not clear */
static int snn_text(int lim, int lh, char* out, int max)
{
    int top, bottom, len = 0, x0 = 0, x1 = 0, t2, b2, cyr = 0;
    out[0] = 0;
    if (!snn_label(lim) || !snn_line(0, lh, &top, &bottom) || top > lh * 3 / 2)   /* too far below the distance: something else */
        return 0;
    const int up = top - lh / 2 > 0 ? top - lh / 2 : 0;   /* a capital's hook stands free above the line */
    if (!snn_read_line(up, bottom, lh, lim, out, &len, max, &x0, &cyr))
        return 0;
    const float cap = snn.cap;
    if (snn_line(bottom + 1, lh, &t2, &b2) && t2 - bottom < cap) {   /* a long name goes on in the next line: as high, and below its start */
        int more = 0;
        for (int k = 0; k < snn.nc; ++k)
            more += snn.c[k].y0 >= t2 && snn.c[k].y1 <= b2 && abs(snn.c[k].x0 - x0) <= 3 && snn.c[k].y1 - snn.c[k].y0 + 1 >= cap * 0.65f;
        if (more && (!snn_read_line(t2 - (int)(cap * 0.4f) > bottom ? t2 - (int)(cap * 0.4f) : bottom + 1, b2, lh, lim, out, &len, max, &x1, &cyr) ||
                     fabsf(snn.cap - cap) > 2))
            return 0;
    }
    return 1;
}

/* the name on the card sn_read() has just read (the same picture) -> out (UTF-8) and 1; 0: none, or not every letter is clear */
static int sn_name(const uint8_t* y, int w, int h, int stride, char* out, int max)
{
    static uint8_t was[SNN_W * SNN_H];
    static char last[SNN_NAME];
    static int lw, lhh, idle;
    int top, bottom, peak, most = 0, other = 0;
    const int lh = sn_at.y1 - sn_at.y0 + 1;
    out[0] = 0;
    if (!sn_at.ok || !(peak = snn_ink(y, w, h, stride)))
        return 0;
    if (lw == snn.w && lhh == snn.h) {   /* the same picture as last time: the same name, without the work */
        for (int i = 0; i < lw * lhh && other < 4; ++i)
            other += abs(was[i] - snn.ink[i]) > 70;
        if (other < 4 && last[0]) {
            snprintf(out, (size_t)max, "%s", last);
            return 1;
        }
        if (other < 4 && ++idle % 6)   /* not clear last time: every sixth picture is tried again (reading takes the head unit up to half a second) */
            return 0;
    }
    last[0] = 0;
    if (other >= 4 || lw != snn.w || lhh != snn.h)
        idle = 0;
    memcpy(was, snn.ink, (size_t)(snn.w * snn.h));
    lw = snn.w;
    lhh = snn.h;
    if (!snn_label(peak * 3 / 10 > 30 ? peak * 3 / 10 : 30) || !snn_line(0, lh, &top, &bottom))
        return 0;
    for (int k = 0; k < snn.nc; ++k)   /* the name may be fainter than the distance: its own strongest ink decides where a letter ends */
        if (snn.c[k].y0 >= top && snn.c[k].y1 <= bottom && snn.c[k].x0 && snn.c[k].x1 < snn.w - 1 && snn.c[k].n > lh)
            for (int yy = snn.c[k].y0; yy <= snn.c[k].y1; ++yy)
                for (int xx = snn.c[k].x0; xx <= snn.c[k].x1; ++xx)
                    if (snn.lab[yy * snn.w + xx] == k + 1 && snn.ink[yy * snn.w + xx] > most)
                        most = snn.ink[yy * snn.w + xx];
    if (most * 5 < peak * 2)
        return 0;
    if (!snn_text(most * 45 / 100, lh, out, max) && !snn_text(most * 34 / 100, lh, out, max)) {   /* a letter's thin part may be faint */
        out[0] = 0;
        return 0;
    }
    snprintf(last, sizeof(last), "%s", out);
    return 1;
}
#endif

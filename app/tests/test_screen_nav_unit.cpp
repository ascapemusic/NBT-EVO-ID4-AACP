// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
/* The NBT's own (2.3). Host test of sn_unit: the unit's letters by their boxes, also in Cyrillic (2.3). Boxes of a sans font with digits 30 high:
 * x height 22, ascender 31. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "cluster/nbt_screen_nav.h"
static int bad;
static void unit(const char* what, int want, int n, int w1, int h1, int d1, int w2, int h2, int d2)
{
    const int base = 100, l[2] = {0, 1};
    sn.c[0].x0 = 0; sn.c[0].x1 = w1 - 1; sn.c[0].y1 = base + d1; sn.c[0].y0 = base + d1 - h1 + 1;
    sn.c[1].x0 = w1 + 3; sn.c[1].x1 = w1 + 2 + w2; sn.c[1].y1 = base + d2; sn.c[1].y0 = base + d2 - h2 + 1;
    const int got = sn_unit(l, n, 30, base);
    printf("%s %s: %d\n", got == want ? "ok  " : "FAIL", what, got);
    bad += got != want;
}
int main(void)
{
    unit("km", 3, 2, 20, 31, 0, 33, 22, 0);
    unit("km in Cyrillic", 3, 2, 18, 22, 0, 27, 22, 0);
    unit("m", 1, 1, 33, 22, 0, 0, 1, 0);
    unit("m in Cyrillic", 1, 1, 27, 22, 0, 0, 1, 0);
    unit("mi", 5, 2, 33, 22, 0, 5, 31, 0);
    unit("ft", 6, 2, 13, 31, 0, 12, 27, 0);
    unit("yd", 7, 2, 20, 30, 8, 20, 31, 0);
    unit("no unit: 'on'", 0, 2, 21, 22, 0, 19, 22, 0);
    unit("no unit: 'na' in Cyrillic", 0, 2, 20, 22, 0, 19, 22, 0);
    unit("no unit: 'Rd'", 0, 2, 24, 30, 0, 20, 31, 0);
    puts(bad ? "SCREEN UNIT TEST FAILED" : "SCREEN UNIT TEST OK");
    return bad != 0;
}

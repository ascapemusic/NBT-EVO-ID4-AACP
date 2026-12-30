/* SPDX-License-Identifier: GPL-3.0-only
 *
 * CarPlay's own address on the car's hotspot, next to the car's (nbt_carplay_id4.c, --sound): <network>.2, or the next one up
 * to .9 when the car does not take that. After some restarts in a row it refused .2 with "File exists" each time (MINI F54,
 * 2026-12-30), and sound and calls stayed with Bluetooth. The iPhone is told the address, so any will do; the car gives its
 * phones .100 to .110.
 */
#ifndef OWN_ADDRESS_H
#define OWN_ADDRESS_H

#include <stdio.h>

/* car: the car's own address. set() tries one and returns 0 if it is there now. 0 = out has it, -1 = none to be had */
static int own_address(const char* car, char* out, unsigned size, int (*set)(void*, const char*), void* arg)
{
    unsigned a, b, c, d, k;
    if (sscanf(car, "%u.%u.%u.%u", &a, &b, &c, &d) != 4)
        return -1;
    for (k = 2; k <= 9; ++k) {
        if (k == d)
            continue;
        snprintf(out, size, "%u.%u.%u.%u", a, b, c, k);
        if (!set(arg, out))
            return 0;
    }
    out[0] = 0;
    return -1;
}

#endif

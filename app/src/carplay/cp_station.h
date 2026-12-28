/* The iPhone's IPv4 address, from what it sends itself (cp_wifi.c).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * nbt_wifi tells us the address when it gives one (WL_LEASE). An iPhone that has one already, as after a restart of our
 * service, joins the Wi-Fi again without asking for it: its address stayed unknown, it was never "heard", and
 * CarPlayStartSession waited the full 15 s for it (car 2026-12-24; it had been on the Wi-Fi for 17 s). */
#ifndef CP_STATION_H
#define CP_STATION_H
#include <string.h>

/* an Ethernet frame of `n` bytes from the station `mac` with a sender address of the network ours/mask, other than ours:
 * 1 and that address in `ip`. ARP: the sender's address, IPv4: the source; a probe (0.0.0.0) or 169.254.x.x is none. */
static inline int station_sender(const unsigned char* f, unsigned n, const unsigned char mac[6],
                                 const unsigned char ours[4], const unsigned char mask[4], unsigned char ip[4])
{
    const unsigned char* a;
    int i, host = 0;
    if (n < 34 || f[12] != 8 || (f[13] != 6 && f[13] != 0) || memcmp(f + 6, mac, 6))
        return 0;
    a = f[13] == 6 ? f + 28 : f + 26;
    for (i = 0; i < 4; ++i) {
        if ((a[i] ^ ours[i]) & mask[i])
            return 0;
        host |= a[i] & ~mask[i] & 0xff;
    }
    if (!host || !memcmp(a, ours, 4))
        return 0;
    memcpy(ip, a, 4);
    return 1;
}
#endif

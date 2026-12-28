/* nbt_carplay: the car's own Bluetooth address, given to iOS (AirPlay bluetoothIDs, iAP2 Bluetooth transport
 * component) so the iPhone knows the CarPlay car and its Bluetooth car are one. With a made-up address, an iPhone on
 * the car's Bluetooth sent call audio over CarPlay while the car's own hands-free took the call and muted it; with the
 * real one, calls go over the car's Bluetooth hands-free and work (seen in a car, 2026-12-10).
 * The NBT keeps it in /var/opt/conn/bdaddr.txt as 12 hex digits ("02ABCD000764").
 * No other part of nbt_carplay is needed here, so test_btaddr_host.c tests it on the PC.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <stdio.h>
#include <string.h>
#include "cp.h"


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

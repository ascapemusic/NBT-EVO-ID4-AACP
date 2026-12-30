/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef NBT_WIFI_OS_H
#define NBT_WIFI_OS_H
int random_bytes(unsigned char* out, unsigned n);   /* nbt_wifi.c; -1: from the clock only, can be guessed */
unsigned cp_rand32(void);
#endif

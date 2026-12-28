/* nbt-carplay on iDrive 4, by cable (cp_wired.c)
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef NBT_CARPLAY_WIRED_H
#define NBT_CARPLAY_WIRED_H

/* nbt-carplay --usb: one run of ourselves with --usb-session per iPhone connection, until told to stop */
int wired_service(int argc, char** argv);
/* --usb-session: waits for an iPhone on the cable and runs one CarPlay session; 0 = it was there and went */
int wired_session(void);

#endif

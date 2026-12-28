/* cp_wifi.c: the USB Wi-Fi stick's network, through nbt-wifi (--stick).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#ifndef CP_WIFI_H
#define CP_WIFI_H
#include "../wifi/wifi_link.h"

int wifi_link_start(unsigned port);                         /* after net_init(); 0: WIFI_LINK_PORT */
int wifi_link_wait(struct wl_up* up, int timeout_ms);       /* until the network is there (-1: for ever): 0, -1 */
int wifi_link_is_up(void);
const char* wifi_link_address(void);                        /* ours: "192.168.105.1" */
long long wifi_link_lease_ms(void);                         /* ms_now() when it got an address; 0 */
long long wifi_link_heard_ms(void);                         /* ... of the last packet from that address; 0 */
void wifi_link_ask(void);                                   /* ARP: is the iPhone there? */
void wifi_link_hang_up(void);                               /* its TCP connections reset */
void wifi_link_poll(int connected);   /* often, from one thread: ends the session when the network or the iPhone is gone */

#endif

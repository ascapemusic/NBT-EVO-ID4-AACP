/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu */
/* The USB Wi-Fi sticks nbt_wifi drives, by chip: from FreeBSD's rtwn and Linux's rtw88, rtw89 and mt76 tables (2026-12-21).
 * On an NBT ran: TP-Link Archer T2U Nano (2357:011e), Archer T3U (2357:012d) and TL-WN725N. On iDrive 4: none yet. The USB
 * watchers of nbt-aad, which must not take a stick for a phone, have the numbers in src/usb_sticks.hpp (tests/test_usb_sticks.cpp). */
#ifndef NBT_WIFI_IDS_H
#define NBT_WIFI_IDS_H

#define WIFI_CHIPS 15   /* 0: FreeBSD rtwn (RTL8821AU / RTL8811AU), 1-5: Linux rtw88, 6-9: rtw89, 10-13: mt76, 14: FreeBSD rtwn (RTL8188EUS) */
#define WIFI_CHIP_RTW89 6
#define WIFI_CHIP_MT76 10
#define WIFI_CHIP_R88EU 14   /* 2.4 GHz only */
#define WIFI_CHIP_CD 99   /* no chip: the stick still shows the CD with its Windows driver; after an eject it comes back as itself */

struct wifi_stick_id {
    unsigned vendor, product;
    const char* name;
    int chip;
};

static const struct wifi_stick_id WIFI_STICKS[] = {
    {0x2001, 0x3314, "RTL8821AU", 0},   /* D-Link DWA-171 rev A1 */
    {0x2001, 0x3318, "RTL8821AU", 0},   /* D-Link DWA-172 rev A1 */
    {0x7392, 0xa811, "RTL8821AU", 0},   /* Edimax EW-7811UTC */
    {0x7392, 0xa812, "RTL8821AU", 0},   /* Edimax EW-7811UTC */
    {0x056e, 0x400f, "RTL8821AU", 0},   /* Elecom WDB-433SU2M2 */
    {0x0e66, 0x0023, "RTL8821AU", 0},   /* Hawking HD65U */
    {0x0411, 0x0242, "RTL8821AU", 0},   /* Buffalo WI-U2-433DM */
    {0x0411, 0x029b, "RTL8821AU", 0},   /* Buffalo WI-U2-433DHP */
    {0x0846, 0x9052, "RTL8821AU", 0},   /* Netgear A6100 */
    {0x0bda, 0xa811, "RTL8821AU", 0},   /* Realtek RTL8821AU */
    {0x0bda, 0x0811, "RTL8821AU", 0},   /* Realtek RTL8821AU */
    {0x2357, 0x011e, "RTL8821AU", 0},   /* TP-Link Archer T2U Nano */
    {0x2357, 0x0120, "RTL8821AU", 0},   /* TP-Link Archer T2U Plus */
    {0x2357, 0x011f, "RTL8821AU", 0},   /* TP-Link Archer T2U v3 */
    {0x0bda, 0x0820, "RTL8821AU", 0},   /* ? */
    {0x0bda, 0x0821, "RTL8821AU", 0},   /* ? */
    {0x0bda, 0x8822, "RTL8821AU", 0},   /* ? */
    {0x0bda, 0x0823, "RTL8821AU", 0},   /* ? */
    {0x04bb, 0x0953, "RTL8821AU", 0},   /* I-O DATA */
    {0x056e, 0x4007, "RTL8821AU", 0},   /* ELECOM */
    {0x056e, 0x400e, "RTL8821AU", 0},   /* ELECOM */
    {0x2019, 0xab32, "RTL8821AU", 0},   /* Planex */
    {0x20f4, 0x804b, "RTL8821AU", 0},   /* TRENDnet */
    {0x3823, 0x6249, "RTL8821AU", 0},   /* Obihai */
    {0x7392, 0xa813, "RTL8821AU", 0},   /* Edimax */
    {0x7392, 0xb611, "RTL8821AU", 0},   /* Edimax */
    {0x0bda, 0xb812, "RTL8822BU", 1},   /* ? */
    {0x0bda, 0xb82c, "RTL8822BU", 1},   /* ? */
    {0x0bda, 0x2102, "RTL8822BU", 1},   /* CCNC */
    {0x7392, 0xb822, "RTL8822BU", 1},   /* Edimax EW-7822ULC */
    {0x7392, 0xc822, "RTL8822BU", 1},   /* Edimax EW-7822UTC */
    {0x7392, 0xd822, "RTL8822BU", 1},   /* Edimax */
    {0x7392, 0xe822, "RTL8822BU", 1},   /* Edimax */
    {0x7392, 0xf822, "RTL8822BU", 1},   /* Edimax EW-7822UAD */
    {0x0bda, 0xb81a, "RTL8822BU", 1},   /* Default ID */
    {0x0b05, 0x1841, "RTL8822BU", 1},   /* ASUS AC1300 USB-AC55 B1 */
    {0x0b05, 0x184c, "RTL8822BU", 1},   /* ASUS U2 */
    {0x0b05, 0x19aa, "RTL8822BU", 1},   /* ASUS - USB-AC58 rev A1 */
    {0x0b05, 0x1870, "RTL8822BU", 1},   /* ASUS */
    {0x0b05, 0x1874, "RTL8822BU", 1},   /* ASUS */
    {0x2001, 0x331e, "RTL8822BU", 1},   /* Dlink - DWA-181 */
    {0x2001, 0x331c, "RTL8822BU", 1},   /* Dlink - DWA-182 - D1 */
    {0x2001, 0x331f, "RTL8822BU", 1},   /* Dlink - DWA-183 D Ver */
    {0x13b1, 0x0043, "RTL8822BU", 1},   /* Linksys WUSB6400M */
    {0x13b1, 0x0045, "RTL8822BU", 1},   /* Linksys WUSB3600 v2 */
    {0x2357, 0x012d, "RTL8822BU", 1},   /* TP-Link Archer T3U v1 */
    {0x2357, 0x0138, "RTL8822BU", 1},   /* TP-Link Archer T3U Plus v1 */
    {0x2357, 0x0115, "RTL8822BU", 1},   /* TP-Link Archer T4U V3 */
    {0x2357, 0x012e, "RTL8822BU", 1},   /* TP-LINK */
    {0x2357, 0x0116, "RTL8822BU", 1},   /* TP-LINK */
    {0x2357, 0x0117, "RTL8822BU", 1},   /* TP-LINK */
    {0x0846, 0x9055, "RTL8822BU", 1},   /* Netgear A6150 */
    {0x0e66, 0x0025, "RTL8822BU", 1},   /* Hawking HW12ACU */
    {0x04ca, 0x8602, "RTL8822BU", 1},   /* LiteOn */
    {0x20f4, 0x808a, "RTL8822BU", 1},   /* TRENDnet TEW-808UBM */
    {0x20f4, 0x805a, "RTL8822BU", 1},   /* TRENDnet TEW-805UBH */
    {0x056e, 0x4011, "RTL8822BU", 1},   /* ELECOM WDB-867DU3S */
    {0x2c4e, 0x0107, "RTL8822BU", 1},   /* Mercusys MA30H */
    {0x2c4e, 0x010a, "RTL8822BU", 1},   /* Mercusys MA30N */
    {0x2001, 0x3322, "RTL8822BU", 1},   /* D-Link DWA-T185 rev. A1 */
    {0x0411, 0x03d1, "RTL8822BU", 1},   /* BUFFALO WI-U2-866DM */
    {0x0411, 0x03d0, "RTL8822BU", 1},   /* Buffalo WI-U3-866DHP; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x0bda, 0x2006, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0x8731, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0x8811, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0xb820, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0xb82b, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0xc80c, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0xc811, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0xc820, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0xc821, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0xc82a, "RTL8821CU", 2},   /* ? */
    {0x0bda, 0xc82b, "RTL8821CU", 2},   /* ? */
    {0x2001, 0x331d, "RTL8821CU", 2},   /* D-Link */
    {0x7392, 0xc811, "RTL8821CU", 2},   /* Edimax */
    {0x7392, 0xd811, "RTL8821CU", 2},   /* Edimax */
    {0x2c4e, 0x0105, "RTL8821CU", 2},   /* Mercusys */
    {0x2357, 0x013c, "RTL8821CU", 2},   /* TP-Link Archer T2UB Nano, Wi-Fi and Bluetooth in one; not in Linux' table */
    {0x0bda, 0x8812, "RTL8812AU", 3},   /* ? */
    {0x0bda, 0x881a, "RTL8812AU", 3},   /* ? */
    {0x0bda, 0x881b, "RTL8812AU", 3},   /* ? */
    {0x0bda, 0x881c, "RTL8812AU", 3},   /* ? */
    {0x0409, 0x0408, "RTL8812AU", 3},   /* NEC */
    {0x0411, 0x025d, "RTL8812AU", 3},   /* Buffalo */
    {0x04bb, 0x0952, "RTL8812AU", 3},   /* I-O DATA */
    {0x050d, 0x1106, "RTL8812AU", 3},   /* Belkin */
    {0x050d, 0x1109, "RTL8812AU", 3},   /* Belkin */
    {0x0586, 0x3426, "RTL8812AU", 3},   /* ZyXEL */
    {0x0789, 0x016e, "RTL8812AU", 3},   /* Logitec */
    {0x07b8, 0x8812, "RTL8812AU", 3},   /* Abocom */
    {0x0846, 0x9051, "RTL8812AU", 3},   /* Netgear */
    {0x0b05, 0x17d2, "RTL8812AU", 3},   /* ASUS */
    {0x0df6, 0x0074, "RTL8812AU", 3},   /* Sitecom */
    {0x0e66, 0x0022, "RTL8812AU", 3},   /* Hawking */
    {0x1058, 0x0632, "RTL8812AU", 3},   /* WD */
    {0x13b1, 0x003f, "RTL8812AU", 3},   /* Linksys */
    {0x148f, 0x9097, "RTL8812AU", 3},   /* Amped Wireless */
    {0x1740, 0x0100, "RTL8812AU", 3},   /* EnGenius */
    {0x2001, 0x330e, "RTL8812AU", 3},   /* D-Link */
    {0x2001, 0x3313, "RTL8812AU", 3},   /* D-Link */
    {0x2001, 0x3315, "RTL8812AU", 3},   /* D-Link */
    {0x2001, 0x3316, "RTL8812AU", 3},   /* D-Link */
    {0x2019, 0xab30, "RTL8812AU", 3},   /* Planex */
    {0x20f4, 0x805b, "RTL8812AU", 3},   /* TRENDnet */
    {0x2357, 0x0101, "RTL8812AU", 3},   /* TP-Link */
    {0x2357, 0x0103, "RTL8812AU", 3},   /* TP-Link */
    {0x2357, 0x010d, "RTL8812AU", 3},   /* TP-Link */
    {0x2357, 0x010e, "RTL8812AU", 3},   /* TP-Link */
    {0x2357, 0x010f, "RTL8812AU", 3},   /* TP-Link */
    {0x2357, 0x0122, "RTL8812AU", 3},   /* TP-Link */
    {0x2604, 0x0012, "RTL8812AU", 3},   /* Tenda */
    {0x7392, 0xa822, "RTL8812AU", 3},   /* Edimax */
    {0x0bda, 0x8813, "RTL8814AU", 4},   /* ? */
    {0x056e, 0x400b, "RTL8814AU", 4},   /* ? */
    {0x056e, 0x400d, "RTL8814AU", 4},   /* ? */
    {0x0846, 0x9054, "RTL8814AU", 4},   /* ? */
    {0x0b05, 0x1817, "RTL8814AU", 4},   /* ? */
    {0x0b05, 0x1852, "RTL8814AU", 4},   /* ? */
    {0x0b05, 0x1853, "RTL8814AU", 4},   /* ? */
    {0x0e66, 0x0026, "RTL8814AU", 4},   /* ? */
    {0x2001, 0x331a, "RTL8814AU", 4},   /* ? */
    {0x20f4, 0x809a, "RTL8814AU", 4},   /* ? */
    {0x20f4, 0x809b, "RTL8814AU", 4},   /* ? */
    {0x2357, 0x0106, "RTL8814AU", 4},   /* ? */
    {0x7392, 0xa834, "RTL8814AU", 4},   /* ? */
    {0x7392, 0xa833, "RTL8814AU", 4},   /* ? */
    {0x0bda, 0xc82c, "RTL8822CU", 5},   /* ? */
    {0x0bda, 0xc812, "RTL8822CU", 5},   /* ? */
    {0x0bda, 0xc82e, "RTL8822CU", 5},   /* ? */
    {0x0bda, 0xd820, "RTL8822CU", 5},   /* ? */
    {0x0bda, 0xd82b, "RTL8822CU", 5},   /* ? */
    {0x2001, 0x3329, "RTL8822CU", 5},   /* D-Link AC13U rev. A1 */
    {0x0bda, 0xb831, "RTL8851BU", 6},   /* ? */
    {0x0bda, 0xb851, "RTL8851BU", 6},   /* ? */
    {0x2001, 0x332a, "RTL8851BU", 6},   /* D-Link AX9U rev. A1 */
    {0x2c4e, 0x0128, "RTL8851BU", 6},   /* Mercusys MA60XNB */
    {0x3625, 0x010b, "RTL8851BU", 6},   /* TP-Link Archer TX10UB Nano */
    {0x7392, 0xe611, "RTL8851BU", 6},   /* Edimax EW-7611UXB */
    {0x056e, 0x4027, "RTL8851BU", 6},   /* Elecom; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x056e, 0x4028, "RTL8851BU", 6},   /* Elecom; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x0411, 0x0312, "RTL8852AU", 7},   /* ? */
    {0x056e, 0x4020, "RTL8852AU", 7},   /* ? */
    {0x0b05, 0x1997, "RTL8852AU", 7},   /* ? */
    {0x0bda, 0x8832, "RTL8852AU", 7},   /* ? */
    {0x0bda, 0x885a, "RTL8852AU", 7},   /* ? */
    {0x0bda, 0x885c, "RTL8852AU", 7},   /* ? */
    {0x2001, 0x3321, "RTL8852AU", 7},   /* ? */
    {0x2001, 0x3323, "RTL8852AU", 7},   /* ? */
    {0x2001, 0x332c, "RTL8852AU", 7},   /* ? */
    {0x2357, 0x013f, "RTL8852AU", 7},   /* ? */
    {0x2357, 0x0140, "RTL8852AU", 7},   /* ? */
    {0x2357, 0x0141, "RTL8852AU", 7},   /* ? */
    {0x3625, 0x010d, "RTL8852AU", 7},   /* ? */
    {0x3625, 0x010f, "RTL8852AU", 7},   /* ? */
    {0x2c4e, 0x0124, "RTL8852AU", 7},   /* Mercusys; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x37ad, 0x0102, "RTL8852AU", 7},   /* ?; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x0bda, 0xb832, "RTL8852BU", 8},   /* ? */
    {0x0bda, 0xb83a, "RTL8852BU", 8},   /* ? */
    {0x0bda, 0xb852, "RTL8852BU", 8},   /* ? */
    {0x0bda, 0xb85a, "RTL8852BU", 8},   /* ? */
    {0x0bda, 0xa85b, "RTL8852BU", 8},   /* ? */
    {0x0586, 0x3428, "RTL8852BU", 8},   /* ? */
    {0x0b05, 0x1a62, "RTL8852BU", 8},   /* ? */
    {0x0b05, 0x1cb6, "RTL8852BU", 8},   /* ? */
    {0x0db0, 0x6931, "RTL8852BU", 8},   /* ? */
    {0x0db0, 0xf0c8, "RTL8852BU", 8},   /* ? */
    {0x2001, 0x3327, "RTL8852BU", 8},   /* ? */
    {0x3574, 0x6121, "RTL8852BU", 8},   /* ? */
    {0x35bc, 0x0100, "RTL8852BU", 8},   /* ? */
    {0x35bc, 0x0108, "RTL8852BU", 8},   /* ? */
    {0x7392, 0x6822, "RTL8852BU", 8},   /* ? */
    {0x0411, 0x038a, "RTL8852BU", 8},   /* Buffalo; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x04bb, 0x095b, "RTL8852BU", 8},   /* I-O DATA; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x0411, 0x03a6, "RTL8852CU", 9},   /* ? */
    {0x056e, 0x4024, "RTL8852CU", 9},   /* ? */
    {0x0bda, 0xc832, "RTL8852CU", 9},   /* ? */
    {0x0bda, 0xc85a, "RTL8852CU", 9},   /* ? */
    {0x0bda, 0xc85d, "RTL8852CU", 9},   /* ? */
    {0x0db0, 0x991d, "RTL8852CU", 9},   /* ? */
    {0x28de, 0x2432, "RTL8852CU", 9},   /* ? */
    {0x2c7c, 0x8206, "RTL8852CU", 9},   /* ? */
    {0x35b2, 0x0502, "RTL8852CU", 9},   /* ? */
    {0x35bc, 0x0101, "RTL8852CU", 9},   /* ? */
    {0x35bc, 0x0102, "RTL8852CU", 9},   /* ? */
    {0x37ad, 0x0103, "RTL8852CU", 9},   /* ? */
    {0x2357, 0x014d, "RTL8852CU", 9},   /* TP-Link; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x2c4e, 0x0127, "RTL8852CU", 9},   /* Mercusys; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x37ad, 0x0107, "RTL8852CU", 9},   /* ?; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x37ad, 0x0108, "RTL8852CU", 9},   /* ?; 2026-12-27, lwfinger/rtw88 and morrownr/rtw89 */
    {0x148f, 0x7610, "MT7610U", 10},   /* MT7610U */
    {0x13b1, 0x003e, "MT7610U", 10},   /* Linksys AE6000 */
    {0x0e8d, 0x7610, "MT7610U", 10},   /* Sabrent NTWLAC */
    {0x7392, 0xa711, "MT7610U", 10},   /* Edimax 7711mac */
    {0x7392, 0xb711, "MT7610U", 10},   /* Edimax / Elecom */
    {0x148f, 0x761a, "MT7610U", 10},   /* TP-Link TL-WDN5200 */
    {0x148f, 0x760a, "MT7610U", 10},   /* TP-Link unknown */
    {0x0b05, 0x17d1, "MT7610U", 10},   /* Asus USB-AC51 */
    {0x0b05, 0x17db, "MT7610U", 10},   /* Asus USB-AC50 */
    {0x0df6, 0x0075, "MT7610U", 10},   /* Sitecom WLA-3100 */
    {0x2019, 0xab31, "MT7610U", 10},   /* Planex GW-450D */
    {0x2001, 0x3d02, "MT7610U", 10},   /* D-LINK DWA-171 rev B1 */
    {0x0586, 0x3425, "MT7610U", 10},   /* Zyxel NWD6505 */
    {0x07b8, 0x7610, "MT7610U", 10},   /* AboCom AU7212 */
    {0x04bb, 0x0951, "MT7610U", 10},   /* I-O DATA WN-AC433UK */
    {0x057c, 0x8502, "MT7610U", 10},   /* AVM FRITZ!WLAN USB Stick AC 430 */
    {0x293c, 0x5702, "MT7610U", 10},   /* Comcast Xfinity KXW02AAA */
    {0x20f4, 0x806b, "MT7610U", 10},   /* TRENDnet TEW-806UBH */
    {0x7392, 0xc711, "MT7610U", 10},   /* Devolo Wifi ac Stick */
    {0x0df6, 0x0079, "MT7610U", 10},   /* Sitecom Europe B.V. ac  Stick */
    {0x2357, 0x0123, "MT7610U", 10},   /* TP-LINK T2UHP_US_v1 */
    {0x2357, 0x010b, "MT7610U", 10},   /* TP-LINK T2UHP_UN_v1 */
    {0x2357, 0x0105, "MT7610U", 10},   /* TP-LINK Archer T1U */
    {0x0e8d, 0x7630, "MT7610U", 10},   /* MT7630U */
    {0x0e8d, 0x7650, "MT7610U", 10},   /* MT7650U */
    {0x0b05, 0x1833, "MT7612U", 11},   /* Asus USB-AC54 */
    {0x0b05, 0x17eb, "MT7612U", 11},   /* Asus USB-AC55 */
    {0x0b05, 0x180b, "MT7612U", 11},   /* Asus USB-N53 B1 */
    {0x0e8d, 0x7612, "MT7612U", 11},   /* Aukey USBAC1200 - Alfa AWUS036ACM */
    {0x057c, 0x8503, "MT7612U", 11},   /* Avm FRITZ!WLAN AC860 */
    {0x056e, 0x400a, "MT7612U", 11},   /* ELECOM WDC-867SU3S */
    {0x0e8d, 0x7632, "MT7612U", 11},   /* HC-M7662BU1 */
    {0x0471, 0x2126, "MT7612U", 11},   /* LiteOn WN4516R module, nonstandard USB connector */
    {0x0471, 0x7600, "MT7612U", 11},   /* LiteOn WN4519R module, nonstandard USB connector */
    {0x2c4e, 0x0103, "MT7612U", 11},   /* Mercury UD13 */
    {0x0846, 0x9014, "MT7612U", 11},   /* Netgear WNDA3100v3 */
    {0x0846, 0x9053, "MT7612U", 11},   /* Netgear A6210 */
    {0x045e, 0x02e6, "MT7612U", 11},   /* XBox One Wireless Adapter */
    {0x045e, 0x02fe, "MT7612U", 11},   /* XBox One Wireless Adapter */
    {0x2357, 0x0137, "MT7612U", 11},   /* TP-Link TL-WDN6200 */
    {0x0e8d, 0x7961, "MT7921AU", 12},   /* ? */
    {0x3574, 0x6211, "MT7921AU", 12},   /* Comfast CF-952AX */
    {0x0846, 0x9060, "MT7921AU", 12},   /* Netgear, Inc. [A8000,AXE3000] */
    {0x0846, 0x9065, "MT7921AU", 12},   /* Netgear, Inc. A7500 */
    {0x35bc, 0x0107, "MT7921AU", 12},   /* TP-Link TXE50UH */
    {0x0e8d, 0x6639, "MT7925U", 13},   /* ? */
    {0x0e8d, 0x7925, "MT7925U", 13},   /* ? */
    {0x0846, 0x9050, "MT7925U", 13},   /* Netgear, Inc. A8500 */
    {0x0846, 0x9072, "MT7925U", 13},   /* Netgear, Inc. A9000 */
    {0x0bda, 0x8179, "RTL8188EUS", WIFI_CHIP_R88EU},   /* Realtek's own ID: TP-Link TL-WN725N V2 / V3 and many others */
    {0x0bda, 0x1a2b, "Wi-Fi stick as a driver CD", WIFI_CHIP_CD},   /* Realtek: a stick before its "eject" (wusb_eject) */
    {0, 0, 0, 0}};

static inline const struct wifi_stick_id* wifi_stick(unsigned vendor, unsigned product)
{
    const struct wifi_stick_id* i;
    for (i = WIFI_STICKS; i->vendor; ++i)
        if (i->vendor == vendor && i->product == product)
            return i;
    return 0;
}

#endif

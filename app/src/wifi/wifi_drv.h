/* nbt_wifi: the chip side of a USB stick driven by one of Linux's driver families run in this process, unchanged, over
 * a kernel shim of their own (2026-12-21): rtw89 (Realtek Wi-Fi 6) and mt76 (MediaTek). The same calls
 * as rtw88_nbt.h (rtw88, upstream's), plus several firmware files: MediaTek's chips take a ROM patch and a RAM code.
 * Each family's objects are linked into one with only its wifi_drv global (tools/nosdk/build-wifi.sh), so the
 * shims' own names cannot clash. */
#ifndef NBT_WIFI_DRV_H
#define NBT_WIFI_DRV_H

struct wusb;
struct ap_sta;

/* one firmware file, named as the Linux driver asks for it (request_firmware), e.g. "rtw89/rtw8852b_fw-2.bin" or
 * "mediatek/WIFI_RAM_CODE_MT7961_1.bin"; nbt_wifi read it and checked its size and SHA-256 */
struct wifi_fw {
    const char* name;
    const unsigned char* data;
    unsigned size;
};

struct wifi_drv {
    const char* family;   /* "rtw89", "mt76" */
    /* chip: wifi_ids.h's number. Probe, power on, firmware, the country's regulatory domain, the access point's interface
     * on the channel; mac: the stick's. 0, else < 0 (stop() either way) */
    int (*start)(struct wusb* u, int chip, const struct wifi_fw* fw, unsigned nfw, unsigned channel, const char* country,
                 unsigned char mac[6]);
    int (*beacon)(const unsigned char* b, unsigned n);   /* the first one starts the access point, then: a new TIM */
    int (*tx)(const unsigned char* f, unsigned n);       /* an 802.11 frame, header first, no FCS: 0, -1 */
    void (*sta)(const struct ap_sta* s, int joined);     /* the station associated (again) or left */
    /* one bulk-in transfer (at most 500 ms): its frames to frame(), called without the driver's lock. Their number,
     * -1: gone */
    int (*rx)(void (*frame)(const unsigned char* f, unsigned n));
    void (*stop)(void);
};

extern const struct wifi_drv rtw89_drv, mt76_drv;
extern const struct wifi_drv r88eu_drv;   /* rtwn/rtwn_r88eu.c: the RTL8188EUS, from FreeBSD's rtwn like the RTL8821AU's (2026-12-27) */

#endif

/* wifi.conf in Plugins/NbtAad4 (nobody has to write one): the access point nbt-wifi makes on the USB Wi-Fi stick. Lines
 * "key=value", '#' comments, blank lines; keys: ssid (1..32 bytes; empty: "NBT Wi-Fi " and the end of the car's Bluetooth
 * address), passphrase (8..63 printable ASCII characters; empty: nbt-wifi makes a random one and keeps it in wifi.psk), country
 * (2 letters), channel (auto, 36 or 1..13; auto = 36, 5 GHz).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 */
#ifndef NBT_WIFI_CONF_H
#define NBT_WIFI_CONF_H

#define WIFI_DIR "/var/opt/hmi/data/rw/Plugins/NbtAad4"   /* --dir: our folder on the unit; the firmware is in its folder wifi */
#define WIFI_CONF_NAME "wifi.conf"
#define WIFI_PSK_NAME "wifi.psk"   /* the made passphrase */
#define WIFI_DEFAULT_CHANNEL 36

struct wifi_conf {
    char ssid[33];   /* "": automatic (wifi_ssid_auto) */
    char passphrase[64];
    char country[3];
    unsigned channel;
};

void wifi_conf_defaults(struct wifi_conf* c);
/* the text of a wifi.conf over the defaults: 0, or -1 with the first problem in err ("line 3: passphrase: ...") */
int wifi_conf_parse(const char* text, struct wifi_conf* c, char* err, unsigned err_size);
/* wifi.conf (missing: the defaults), then wifi.psk if the passphrase is empty (still empty: "") */
int wifi_conf_load(const char* path, const char* psk_path, struct wifi_conf* c, char* err, unsigned err_size);
void wifi_ssid_auto(struct wifi_conf* c, unsigned tail);   /* an empty ssid: "NBT Wi-Fi " and these 16 bits; no VIN */
int wifi_passphrase_ok(const char* p);   /* 8..63 printable ASCII characters */

#endif

/* nbt_carplay host test: the car's Bluetooth address (cp_btaddr.c), as text and from a file like the car's bdaddr.txt.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <stdio.h>
#include <string.h>
#include "cp.h"

/* cp_btaddr.c needs only file_read from cp_util.c (which needs Mbed TLS): the same, here */
int file_read(const char* path, void* buf, unsigned size)
{
    FILE* f = fopen(path, "rb");
    size_t n;
    if (!f)
        return -1;
    n = fread(buf, 1, size, f);
    fclose(f);
    return (int)n;
}

static int failed;

static void expect(const char* what, int ok)
{
    printf("%s %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok)
        failed = 1;
}

static void good(const char* text, const char* want)
{
    unsigned char mac[6];
    char out[18], what[120];
    const int r = bt_address_parse(text, mac, out);
    snprintf(what, sizeof(what), "\"%s\" -> %s", text, want);
    expect(what, !r && !strcmp(out, want) && mac[0] == 0x02 && mac[5] == 0x64);
}

static void bad(const char* text)
{
    unsigned char mac[6] = {1, 2, 3, 4, 5, 6};
    char out[18] = "untouched", what[120];
    snprintf(what, sizeof(what), "\"%s\" refused, nothing changed", text);
    expect(what, bt_address_parse(text, mac, out) == -1 && mac[0] == 1 && !strcmp(out, "untouched"));
}

static void file(const char* content, int n, const char* want)
{
    static const char path[] = "/tmp/test_btaddr_host.tmp";
    unsigned char mac[6];
    char out[18], what[160];
    FILE* f = fopen(path, "wb");
    int r;
    fwrite(content, 1, (size_t)n, f);
    fclose(f);
    r = bt_address_read(path, mac, out);
    snprintf(what, sizeof(what), "file of %d bytes -> %s", n, want ? want : "refused");
    expect(what, want ? !r && !strcmp(out, want) : r == -1);
    remove(path);
}

int main(void)
{
    unsigned char mac[6];
    char out[18], big[200];
    /* the NBT's own form (/var/opt/conn/bdaddr.txt) and other ways to write it */
    good("02ABCD000764", "02:AB:CD:00:07:64");
    good("02abcd000764\n", "02:AB:CD:00:07:64");
    good("  02ABCD000764\r\n", "02:AB:CD:00:07:64");
    good("02:AB:CD:00:07:64", "02:AB:CD:00:07:64");
    good("02-ab-cd-00-07-64", "02:AB:CD:00:07:64");
    bad("");
    bad("\n");
    bad("02ABCD0007");            /* too short */
    bad("02ABCD00076");
    bad("02ABCD0007645");         /* too long */
    bad("02ABCD000764 00");
    bad("02:AB:CD:00:07");
    bad("02:AB:CD:00:07:64:00");
    bad("02:ABCD000764");         /* gaps mixed */
    bad("02:AB-CD:00:07:64");
    bad("02AB:CD000764");
    bad("G2ABCD000764");          /* not hex */
    bad("02ABCD00076Z");
    bad("000000000000");          /* no address */
    bad("FFFFFFFFFFFF");
    bad("ff:ff:ff:ff:ff:ff");
    file("02ABCD000764", 12, "02:AB:CD:00:07:64");
    file("02ABCD000764\n", 13, "02:AB:CD:00:07:64");
    file("", 0, 0);
    file("02ABCD00\0" "0764", 13, 0);   /* a zero byte in the middle */
    memset(big, ' ', sizeof(big));
    memcpy(big, "02ABCD000764", 12);
    file(big, (int)sizeof(big), 0);     /* longer than an address file */
    expect("no file -> refused", bt_address_read("test_btaddr_host.missing", mac, out) == -1);
    puts(failed ? "== FAILED" : "== all OK");
    return failed;
}

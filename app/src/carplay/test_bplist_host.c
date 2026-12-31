/* nbt_carplay host test: the binary property list decoder (cp_bplist.c) with data no iPhone sends: anybody who connects
 * to the receiver can send one (before pairing), so nothing in it may be read past its end or expand without limit.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   gcc -std=gnu99 -Wall -Wextra -fsanitize=address,undefined -Isrc/carplay src/carplay/test_bplist_host.c \
 *       src/carplay/cp_bplist.c -o test_bplist && ./test_bplist        (exit 0 = every check passed)
 *
 * After valinet/nbt-aacp's test of the same name (PR 20): a count larger than the data (also one near 2^32), a plist
 * whose shared references expand without end, and one that references a large data object many times are refused; a
 * single 200 KB data object, and a plist as large as a real one, still decode.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cp_bplist.h"

static int g_failed;

static void check(const char* what, int ok)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    g_failed += !ok;
}

static unsigned char b[300000];
static unsigned at, g_off[64], g_objects;

static void begin(void)
{
    memcpy(b, "bplist00", 8);
    at = 8;
    g_objects = 0;
}

static void object_here(void)
{
    g_off[g_objects++] = at;
}

static void be4(unsigned v)
{
    b[at++] = (unsigned char)(v >> 24);
    b[at++] = (unsigned char)(v >> 16);
    b[at++] = (unsigned char)(v >> 8);
    b[at++] = (unsigned char)v;
}

/* 4-byte offsets, 2-byte references, the first object on top. Decoded from a block of exactly its size, so a read past
 * the end is seen by AddressSanitizer */
static struct bp* decode(void)
{
    const unsigned table = at;
    unsigned i;
    unsigned char* exact;
    struct bp* v;
    for (i = 0; i < g_objects; ++i)
        be4(g_off[i]);
    memset(b + at, 0, 32);
    b[at + 6] = 4;
    b[at + 7] = 2;
    b[at + 15] = (unsigned char)g_objects;
    at += 28;
    be4(table);
    exact = (unsigned char*)malloc(at);
    memcpy(exact, b, at);
    v = bp_decode(exact, at);
    free(exact);
    return v;
}

int main(void)
{
    static const unsigned char marks[3] = {0x4f, 0x5f, 0x6f};   /* data, ASCII, UTF-16 */
    static const unsigned counts[4] = {100, 0x7fffffff, 0xfffffff0u, 0xffffffffu};
    struct bp* v;
    unsigned i, k;
    for (i = 0; i < 3; ++i)
        for (k = 0; k < 4; ++k) {
            char what[80];
            begin();
            object_here();
            b[at++] = marks[i];
            b[at++] = 0x12;
            be4(counts[k]);
            b[at++] = 'x';
            v = decode();
            snprintf(what, sizeof(what), "object %02x with a count of %u and 1 byte of data is refused", marks[i], counts[k]);
            check(what, v == 0);
            bp_free(v);
        }
    begin();   /* 31 arrays, each with the next one twice: 2^31 objects */
    for (i = 0; i < 31; ++i) {
        object_here();
        b[at++] = 0xa2;
        for (k = 0; k < 2; ++k) {
            b[at++] = 0;
            b[at++] = (unsigned char)(i + 1);
        }
    }
    object_here();
    b[at++] = 0x09;
    v = decode();
    check("shared references that expand without end are refused", v == 0);
    bp_free(v);
    for (k = 0; k < 3; ++k) {   /* one array with the same data object `refs` times */
        static const unsigned size[3] = {2000, 200000, 2000}, refs[3] = {20000, 1, 2000};
        begin();
        object_here();
        b[at++] = 0xaf;
        b[at++] = 0x11;
        b[at++] = (unsigned char)(refs[k] >> 8);
        b[at++] = (unsigned char)refs[k];
        for (i = 0; i < refs[k]; ++i) {
            b[at++] = 0;
            b[at++] = 1;
        }
        object_here();
        b[at++] = 0x4f;
        b[at++] = 0x12;
        be4(size[k]);
        memset(b + at, 0x5a, size[k]);
        at += size[k];
        v = decode();
        if (!k)   /* 42 KB of plist, 40 MB once expanded */
            check("shared references to a large data object are refused", v == 0);
        else
            check(k == 1 ? "one 200 KB data object still decodes" : "4 MB in all still decode",
                  v && v->type == BP_ARRAY && v->n == refs[k] && v->items[refs[k] - 1]->type == BP_DATA &&
                      v->items[refs[k] - 1]->n == size[k]);
        bp_free(v);
    }
    {   /* more than a real SETUP has: 3000 entries, encoded and decoded */
        struct bp* list = bp_array();
        unsigned char* e;
        unsigned n;
        for (i = 0; i < 1000; ++i) {
            struct bp* d = bp_add(list, bp_dict());
            bp_set(d, "type", bp_int(i));
            bp_set(d, "audioType", bp_str("media"));
        }
        e = bp_encode(list, &n);
        v = e ? bp_decode(e, n) : 0;
        check("a plist of 5001 objects still decodes", v && v->n == 1000 && bp_num_or(v->items[999], "type", -1) == 999);
        bp_free(v);
        bp_free(list);
        free(e);
    }
    {   /* what the log says of an iPhone's SETUP: not whose it is */
        struct bp* d = bp_dict();
        char text[400];
        bp_set(d, "name", bp_str("Eve's iPhone"));
        bp_set(d, "osName", bp_str("iPhone OS"));
        bp_set(d, "deviceID", bp_str("00:11:22:33:44:ab"));
        bp_set(d, "macAddress", bp_str(""));
        bp_set(d, "sessionUUID", bp_str("F3D9AD64-1111"));
        unsetenv("NBT_VERBOSE");
        bp_print(d, text, sizeof(text));
        check("the log hides the iPhone's name, address and session",
              !strcmp(text, "{name: \"***\", osName: \"iPhone OS\", deviceID: \"ab\", macAddress: \"\", sessionUUID: \"***\"}"));
        setenv("NBT_VERBOSE", "1", 1);
        bp_print(d, text, sizeof(text));
        check("NBT_VERBOSE=1 shows them", strstr(text, "Eve's iPhone") && strstr(text, "00:11:22:33:44:ab"));
        unsetenv("NBT_VERBOSE");
        bp_free(d);
    }
    printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed;
}

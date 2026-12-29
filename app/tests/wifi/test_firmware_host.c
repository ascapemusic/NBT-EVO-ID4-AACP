// SPDX-License-Identifier: GPL-3.0-only
// Host test: nbt_wifi.c's load_firmware (cut out of it by test_carplay_host.sh), with the real files.
//   firmware FOLDER-WITH-THE-SINGLE-FILES PACK EMPTY-FOLDER
#undef NDEBUG
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <mbedtls/sha256.h>
static const char* g_dir;
static char g_said[4000];
static void say(const char* fmt, ...)
{
    const size_t n = strlen(g_said);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_said + n, sizeof(g_said) - n, fmt, ap);
    va_end(ap);
}
#include "firmware.inc"
enum { N = sizeof(FIRMWARE) / sizeof(FIRMWARE[0]) };

static void copy(const char* from, const char* to, long damage)
{
    long n;
    FILE* f = fopen(from, "rb");
    assert(f);
    unsigned char* b = fw_read(f, 0, -1, &n);
    assert(b && !fclose(f));
    if (damage >= 0)
        b[damage] ^= 1;
    f = fopen(to, "wb");
    assert(f && fwrite(b, 1, (size_t)n, f) == (size_t)n && !fclose(f));
    free(b);
}
static int loads(const char* path, int k)
{
    unsigned size = 0;
    g_said[0] = 0;
    unsigned char* b = load_firmware(path, k, &size);
    const int ok = b != 0;
    assert(!ok || size == FIRMWARE[k].size);
    free(b);
    return ok;
}

int main(int argc, char** argv)
{
    char wifi[300], pack[340], one[400], src[400];
    int k, packed = 0;
    assert(argc == 4);
    g_dir = argv[3];
    snprintf(wifi, sizeof(wifi), "%s/wifi", g_dir);
    snprintf(pack, sizeof(pack), "%s/" FIRMWARE_PACK, wifi);
    assert(!mkdir(wifi, 0755));
    for (k = 0; k < N; ++k)                             /* nothing there */
        assert(!loads(0, k) && strstr(g_said, FIRMWARE[k].packed ? "install Android Auto again" : "see INSTALL.md"));
    copy(argv[2], pack, -1);
    for (k = 0; k < N; ++k) {                           /* every chip's part of the pack */
        assert(loads(0, k) == FIRMWARE[k].packed);
        assert(strstr(g_said, FIRMWARE[k].packed ? "(" FIRMWARE_PACK : "see INSTALL.md"));
        packed += FIRMWARE[k].packed;
    }
    assert(packed == 10);
    long off = 0;                                       /* one byte of one part is wrong: only that one is refused, */
    for (k = 0; k < 4; ++k)
        off += FIRMWARE[k].size;
    copy(argv[2], pack, off);
    for (k = 0; k < N; ++k)
        assert(loads(0, k) == (FIRMWARE[k].packed && k != 4));
    snprintf(src, sizeof(src), "%s/%s", argv[1], FIRMWARE[4].file);
    snprintf(one, sizeof(one), "%s/%s", wifi, FIRMWARE[4].file);
    copy(src, one, -1);                                 /* unless its own file is there */
    assert(loads(0, 4) && strstr(g_said, "expected") && strstr(g_said, "SHA-256 ok"));
    assert(!truncate(pack, off + 10));                  /* half a pack */
    assert(loads(0, 0) && loads(0, 3) && loads(0, 4) && !loads(0, 5));
    assert(!unlink(pack) && loads(0, 4) && !loads(0, 0));       /* as up to 1.7 beta */
    assert(loads(src, 4) && !loads(src, 3) && !loads("/nowhere", 4));       /* --firmware */
    printf("test_firmware OK\n");
    return 0;
}

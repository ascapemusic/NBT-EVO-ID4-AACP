/* nbt_carplay host test: what the authentication chip gives is checked before it goes to the iPhone (cp_acp.c, and
 * acp_signature_fits of cp_crypto.c with a real RSA-1024 key).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   gcc -std=gnu99 -Wall -Wextra -Isrc/carplay -I$M/include -I$MONO/src -I$MONO/src/optional \
 *       src/carplay/test_acp_host.c src/carplay/cp_crypto.c src/carplay/cp_bplist.c src/carplay/cp_util.c \
 *       $MONO/src/monocypher.c $MONO/src/optional/monocypher-ed25519.c -L$M/library -lmbedcrypto -lpthread -o test_acp
 *   ./test_acp DIR    (a new folder for the state; exit 0 = every check passed)
 *
 * After valinet/nbt-aacp's test of the same name (0d72c220, 005a3c6f). A fake chip behind open / read / write that
 * signs with its own key. BMW's iPod driver uses the chip at the same time: one of our register reads then gets the
 * register BMW just read (its version, 0x00) instead of ours, and BMW's challenge can land after our start, so the
 * chip signs that one.
 */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "mbedtls/rsa.h"

static int fake_open(const char* path, int flags, ...);
static ssize_t fake_read(int fd, void* buf, size_t n);
static ssize_t fake_write(int fd, const void* buf, size_t n);
static int fake_close(int fd);
#define open fake_open
#define read fake_read
#define write fake_write
#define close fake_close
#include "cp_acp.c"
#undef open
#undef read
#undef write
#undef close

struct cp_options g_opt;
volatile int g_stop;

int cp_stopping(void)
{
    return g_stop;
}

static unsigned char g_chip_cert[908];
static mbedtls_rsa_context g_key;
static unsigned g_ptr;        /* the chip's register pointer */
static unsigned g_bad_version; /* so many of the next version reads are disturbed */
static unsigned g_bmw_reads;  /* so many of our next certificate reads get BMW's register instead */
static unsigned g_cert_reads; /* whole reads of the certificate (its length register) */
static unsigned char g_chal[128], g_sig[128], g_status;
static unsigned g_chaln, g_signs, g_bmw_signs;   /* signings started; the next g_bmw_signs of them sign BMW's challenge */
static unsigned g_errors;     /* the next signings end with an error */
static int g_stop_in_sign;

static int fake_open(const char* path, int flags, ...)
{
    (void)path;
    (void)flags;
    return 3;
}

static int fake_close(int fd)
{
    (void)fd;
    return 0;
}

static ssize_t fake_write(int fd, const void* buf, size_t n)
{
    const unsigned char* b = (const unsigned char*)buf;
    (void)fd;
    g_ptr = b[0];
    if (n > 1 && g_ptr == 0x21)
        memcpy(g_chal, b + 1, g_chaln = (unsigned)n - 1);
    if (n > 1 && g_ptr == 0x10 && b[1] == 1) {
        ++g_signs;
        g_status = 0x10;
        if (g_errors) {
            --g_errors;
            g_status = 0x80;
        }
        if (g_bmw_signs) {   /* another challenge each time */
            memset(g_chal, 0xb0 + (int)g_bmw_signs, g_chaln);
            --g_bmw_signs;
        }
        if (mbedtls_rsa_pkcs1_sign(&g_key, cp_rng, 0, MBEDTLS_MD_SHA1, 20, g_chal, g_sig))
            memset(g_sig, 0, sizeof(g_sig));
        if (g_stop_in_sign)
            g_stop = 1;
    }
    if (g_ptr == 0x30)
        ++g_cert_reads;
    if (g_ptr == 0x33 && g_bmw_reads) {
        --g_bmw_reads;
        g_ptr = 0x00;
    }
    return (ssize_t)n;
}

static ssize_t fake_read(int fd, void* buf, size_t n)
{
    static const unsigned char version[4] = {0x03, 0x00, 0x02, 0x00};
    unsigned char* out = (unsigned char*)buf;
    (void)fd;
    memset(out, 0, n);
    if (g_ptr == 0x00) {
        static const unsigned char bad[4] = {0x01, 0x00, 0xff, 0xff};
        memcpy(out, g_bad_version ? bad : version, n < 4 ? n : 4);
        if (g_bad_version)
            --g_bad_version;
    } else if (g_ptr == 0x10)
        out[0] = g_status;
    else if (g_ptr == 0x11)
        put16(out, 128);
    else if (g_ptr == 0x12)
        memcpy(out, g_sig, n);
    else if (g_ptr == 0x30)
        put16(out, sizeof(g_chip_cert));
    else if (g_ptr >= 0x31 && (g_ptr - 0x31) * 128 < sizeof(g_chip_cert))
        memcpy(out, g_chip_cert + (g_ptr - 0x31) * 128, n);
    return (ssize_t)n;
}

static int g_fail;

static void check(int ok, const char* what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    g_fail += !ok;
}

/* a certificate of 908 bytes with the key at 300, as X.509 carries it */
static void make_cert(const mbedtls_rsa_context* k)
{
    static const unsigned char head[] = {0x30, 0x81, 0x89, 0x02, 0x81, 0x81, 0x00};
    unsigned i;
    for (i = 0; i < sizeof(g_chip_cert); ++i)
        g_chip_cert[i] = (unsigned char)(i * 7 + 3);
    memcpy(g_chip_cert + 300, head, sizeof(head));
    mbedtls_rsa_export_raw(k, g_chip_cert + 307, 128, 0, 0, 0, 0, 0, 0, 0, 0);
    g_chip_cert[435] = 0x02;
    g_chip_cert[436] = 3;
    mbedtls_rsa_export_raw(k, 0, 0, 0, 0, 0, 0, 0, 0, g_chip_cert + 437, 3);
}

static int right(const unsigned char* cert, unsigned n)
{
    return n == sizeof(g_chip_cert) && !memcmp(cert, g_chip_cert, n);
}

static void restart(void)   /* as a new start of the program: the certificate is read again */
{
    g_certn = 0;
    memset(g_cert, 0, sizeof(g_cert));
    g_cert_reads = 0;
}

int main(int argc, char** argv)
{
    const unsigned char* cert = 0;
    unsigned n = 0, sn = 0, i;
    unsigned char ours[20], want[128], sig[128], other[128], h[20];
    mbedtls_rsa_context key2;
    if (argc != 2 || cp_random_init())
        return 2;
    g_opt.state_dir = argv[1];
    mkdir(argv[1], 0700);
    mbedtls_rsa_init(&g_key);
    mbedtls_rsa_init(&key2);
    if (mbedtls_rsa_gen_key(&g_key, cp_rng, 0, 1024, 65537) || mbedtls_rsa_gen_key(&key2, cp_rng, 0, 1024, 65537))
        return 2;
    make_cert(&g_key);

    printf("-- the version and the certificate\n");
    g_bad_version = 2;
    check(acp_open() == 0 && acp_major() == 2, "the version: disturbed reads are repeated");
    check(g_cert_reads == 0, "at the start: the version only, no certificate register read");
    check(!acp_cert(&cert, &n) && right(cert, n) && g_cert_reads == 2, "the first time: read twice, the same");
    check(!acp_cert(&cert, &n) && right(cert, n) && g_cert_reads == 2, "then kept (AirPlay's auth-setup gets the same)");
    restart();
    check(!acp_cert(&cert, &n) && right(cert, n) && g_cert_reads == 1, "the next start: one read with the known fingerprint");
    restart();
    g_bmw_reads = 1;
    check(!acp_cert(&cert, &n) && right(cert, n) && g_cert_reads == 2, "a disturbed read: read again");
    restart();
    g_bmw_reads = 1;
    state_write("acp-certificate-check", "", 0);
    check(!acp_cert(&cert, &n) && right(cert, n) && g_cert_reads == 3, "disturbed the first time: until two are the same");
    restart();
    state_write("acp-certificate-check", "908 12345678\n", 13);
    check(!acp_cert(&cert, &n) && right(cert, n) && g_cert_reads == 2, "a fingerprint of another chip: two equal reads count");
    restart();
    check(!acp_cert(&cert, &n) && right(cert, n) && g_cert_reads == 1, "and its own is kept from then on");

    printf("-- the signature\n");
    for (i = 0; i < sizeof(ours); ++i)
        ours[i] = (unsigned char)(i * 11 + 1);
    if (mbedtls_rsa_pkcs1_sign(&g_key, cp_rng, 0, MBEDTLS_MD_SHA1, 20, ours, want) ||
        mbedtls_rsa_pkcs1_sign(&key2, cp_rng, 0, MBEDTLS_MD_SHA1, 20, ours, other))
        return 2;
    check(acp_signature_fits(cert, n, ours, 20, want, 128) == 1, "acp_signature_fits: the chip's signature");
    check(acp_signature_fits(cert, n, ours, 20, other, 128) == 0, "acp_signature_fits: another key's signature");
    check(acp_signature_fits(cert, n, ours, 19, want, 128) == 0 && acp_signature_fits(cert, n, ours, 20, want, 127) == 0,
          "acp_signature_fits: wrong lengths");
    check(acp_signature_fits(cert, 400, ours, 20, want, 128) == -1, "acp_signature_fits: no key in the certificate");
    sha1_of(h, ours, 20, 0, 0);
    mbedtls_rsa_pkcs1_sign(&g_key, cp_rng, 0, MBEDTLS_MD_SHA1, 20, h, sig);
    check(acp_signature_fits(cert, n, ours, 20, sig, 128) == 1, "acp_signature_fits: the challenge hashed once more");
    g_signs = 0;
    check(!acp_sign(ours, 20, sig, &sn) && sn == 128 && !memcmp(sig, want, 128) && g_signs == 1, "one that fits: signed once");
    g_signs = 0;
    g_bmw_signs = 1;
    check(!acp_sign(ours, 20, sig, &sn) && !memcmp(sig, want, 128) && g_signs == 2,
          "BMW's challenge signed instead of ours: signed again, ours sent");
    g_signs = 0;
    g_bmw_signs = 2;
    check(!acp_sign(ours, 20, sig, &sn) && !memcmp(sig, want, 128) && g_signs == 3, "twice: the third one sent");
    g_signs = 0;
    g_errors = 1;
    check(!acp_sign(ours, 20, sig, &sn) && !memcmp(sig, want, 128) && g_signs == 2, "the chip ends with an error: signed again");
    g_signs = 0;
    g_errors = 100;
    check(acp_sign(ours, 20, sig, &sn) && g_signs == SIGN_TRIES, "an error each time: given up after three");
    g_errors = 0;
    g_signs = 0;
    g_bmw_signs = 100;
    g_stop_in_sign = 1;
    check(acp_sign(ours, 20, sig, &sn) && g_signs == 1, "the program is asked to end: not signed again");
    g_bmw_signs = 0;
    g_stop_in_sign = g_stop = 0;
    make_cert(&key2);   /* a chip whose signatures the check never takes */
    restart();
    g_signs = 0;
    check(!acp_sign(ours, 20, sig, &sn) && !memcmp(sig, want, 128) && g_signs == 2,
          "the check never fits: the same signature twice, sent");
    g_signs = 0;
    check(!acp_sign(ours, 20, sig, &sn) && !memcmp(sig, want, 128) && g_signs == 1, "then the check is left off: signed once");
    mbedtls_rsa_free(&g_key);
    mbedtls_rsa_free(&key2);
    printf("%s\n", g_fail ? "FAILED" : "all passed");
    return g_fail != 0;
}

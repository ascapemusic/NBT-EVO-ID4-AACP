/* nbt_carplay: the car's Apple authentication chip (ACP 2.0B on I2C bus 0, dev-i2c node below).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * Car 2026-11-23 (nbt_carplay_probe acp): registers are read by writing the register number and reading after a
 * pause (an immediate read fails with EIO while the chip wakes up); version 03 = 2.0B, protocol 2.0, RSA-1024 /
 * SHA-1, certificate 908 bytes; a signature takes about 1.5 s. Used by iAP2 (authentication) and AirPlay
 * (auth-setup), one at a time. BMW's iPod driver (io-fs-media) uses the chip too, under a lock of its own: at the
 * start in configuration 2, and when the iPhone opens Bluetooth iAP. Its writes and reads then land between ours, so
 * the certificate and each signature are checked before they go to the iPhone (acp_cert, acp_sign; the cause and the
 * check of the signature: valinet/nbt-aacp 0d72c220 and 005a3c6f). Our logs up to 2026-12-16: 10 of 100
 * authentications failed, 2 after a signature of about 2.6 s (none of the others took that long) and 8 right after the
 * certificate: one had "257 bytes", three took 750 to 840 ms to read, four looked like any other (908 bytes, ~250 ms).
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "cp.h"
#include "cp_crypto.h"

#ifndef CP_STOPPING
#define CP_STOPPING() g_stop
#endif

#ifndef ACP_NODE
#define ACP_NODE "/dev/i2c/i2c_0/acp"
#endif

static int g_fd = -1;
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static unsigned char g_cert[1280];
static unsigned g_certn;
static unsigned char g_version[4];
static int g_nocheck;   /* the certificate check never fits this chip's signatures: off (acp_sign) */

static int raw_write(const unsigned char* data, unsigned n)
{
    int tries;
    for (tries = 0; tries < 50; ++tries) {
        if (write(g_fd, data, n) == (ssize_t)n)
            return 0;
        usleep(1000);
    }
    say("acp: write of register 0x%02x failed: %s", data[0], strerror(errno));
    return -1;
}

static int reg_read(unsigned reg, unsigned char* out, unsigned n)
{
    const unsigned char r = (unsigned char)reg;
    int tries, k;
    for (tries = 0; tries < 5; ++tries) {
        if (raw_write(&r, 1))
            return -1;
        for (k = 0; k < 20; ++k) {
            usleep(1000);
            if (read(g_fd, out, n) == (ssize_t)n)
                return 0;
        }
    }
    say("acp: read of register 0x%02x (%u bytes) failed: %s", reg, n, strerror(errno));
    return -1;
}

static int reg_write(unsigned reg, const unsigned char* data, unsigned n)
{
    unsigned char b[1 + 128];
    if (n > 128)
        return -1;
    b[0] = (unsigned char)reg;
    memcpy(b + 1, data, n);
    return raw_write(b, n + 1);
}

/* a version such a chip can have. With BMW's driver on the chip the F15 once read 01 .. ff ff (2026-12-11): taken as
 * protocol 255, so AirPlay's challenge was made for a 3.0 chip, and this one refused to sign it */
static int version_known(void)
{
    return ((g_version[0] == 0x03 || g_version[0] == 0x05) && g_version[2] == 2) ||
           (g_version[0] == 0x07 && g_version[2] == 3);
}

int acp_open(void)
{
    int tries, r = -1;
    pthread_mutex_lock(&g_m);
    if (g_fd >= 0) {
        pthread_mutex_unlock(&g_m);
        return 0;
    }
    g_fd = open(ACP_NODE, O_RDWR);
    if (g_fd < 0) {
        say("acp: %s: %s", ACP_NODE, strerror(errno));
        goto fail;
    }
    /* the first answer after a pause can be ff ff ff ff (car 2026-11-23): asked again */
    for (tries = 0; tries < 3; ++tries)
        if (!(r = reg_read(0x00, g_version, 4)) && version_known())
            break;
    if (r || g_version[0] == 0xff)
        goto fail;
    say("acp: version 0x%02x (%s), protocol %u.%u", g_version[0],
        g_version[0] == 0x03 ? "2.0B" : g_version[0] == 0x05 ? "2.0C" : g_version[0] == 0x07 ? "3.0" : "?",
        g_version[2], g_version[3]);
    pthread_mutex_unlock(&g_m);
    return 0;
fail:
    if (g_fd >= 0)
        close(g_fd);
    g_fd = -1;
    pthread_mutex_unlock(&g_m);
    return -1;
}

/* The certificate once from the chip into g_cert: its length, 0 = not read; *check: its fingerprint (FNV-1a) */
static unsigned cert_read(unsigned* check)
{
    unsigned char b[2];
    unsigned i, len, h = 2166136261u;
    if (reg_read(0x30, b, 2))
        return 0;
    len = get16(b);
    if (!len || len > sizeof(g_cert)) {
        say("acp: certificate length %u", len);
        return 0;
    }
    for (i = 0; i * 128 < len; ++i)
        if (reg_read(0x31 + i, g_cert + i * 128, len - i * 128 < 128 ? len - i * 128 : 128))
            return 0;
    for (i = 0; i < len; ++i)
        h = (h ^ g_cert[i]) * 16777619u;
    *check = h;
    return len;
}

/* The certificate is read at the iPhone's first request (aa00), no longer at the start, where BMW's iPod driver may be
 * authenticating the iPhone at the same time; by aa00 usb_open has ended it. Length and timing do not tell a wrong one
 * (the four above), but the chip's certificate never changes, so it counts once two reads in a row gave the same; its
 * fingerprint is kept in the state directory, and from the next start on one read (about 245 ms, as before) that has it
 * is enough. Other reads are repeated. */
#define CERT_READS 5

int acp_cert(const unsigned char** cert, unsigned* n)
{
    char known[32] = "", text[32];
    unsigned check = 0, prev = 0, prevn = 0, tries;
    int k, r = -1;
    if (acp_open())
        return -1;
    pthread_mutex_lock(&g_m);
    if (!g_certn) {
        k = state_read("acp-certificate-check", known, sizeof(known) - 1);
        known[k > 0 ? k : 0] = 0;
        for (tries = 1; tries <= CERT_READS && !CP_STOPPING(); ++tries) {
            const unsigned len = cert_read(&check);
            if (!len)
                continue;
            snprintf(text, sizeof(text), "%u %08x\n", len, check);
            if (!strcmp(text, known) || (len == prevn && check == prev)) {
                g_certn = len;
                break;
            }
            if (prevn || known[0])
                say("acp: certificate read %u: %u bytes, check %08x: not the one before, read again", tries, len, check);
            prevn = len;
            prev = check;
        }
        if (!g_certn) {
            say("acp: no two equal reads of the certificate");
            goto out;
        }
        say("acp: certificate %u bytes, check %08x, %u read(s)", g_certn, check, tries);
        if (strcmp(text, known))
            state_write("acp-certificate-check", text, (unsigned)strlen(text));
    }
    *cert = g_cert;
    *n = g_certn;
    r = 0;
out:
    pthread_mutex_unlock(&g_m);
    return r;
}

int acp_major(void)
{
    return g_version[2] ? g_version[2] : 2;
}

/* challenge length, challenge, start; the status polled until "signature ready" (0x10), up to 5 s or until the program
 * is asked to end */
static int sign_once(const unsigned char* challenge, unsigned clen, unsigned char* sig, unsigned* slen)
{
    unsigned char b[2];
    unsigned i, status = 0, n;
    const long long t0 = ms_now();
    put16(b, clen);
    if (reg_write(0x20, b, 2) || reg_write(0x21, challenge, clen))
        return -1;
    b[0] = 1;
    if (reg_write(0x10, b, 1))
        return -1;
    for (i = 0; i < 250; ++i) {
        usleep(20000);
        if (CP_STOPPING()) {   /* the program is ending: not the rest of the 5 s (the service gives it 5 s in all) */
            say("acp: signing given up after %lld ms: the program is ending", ms_now() - t0);
            return -1;
        }
        if (reg_read(0x10, b, 1) == 0) {
            status = b[0];
            if ((status & 0x70) == 0x10 || (status & 0x80))
                break;
        }
    }
    if ((status & 0x70) != 0x10) {
        say("acp: signing ended with status 0x%02x after %lld ms", status, ms_now() - t0);
        if (reg_read(0x05, b, 1) == 0)
            say("acp: error code 0x%02x", b[0]);
        return -1;
    }
    if (reg_read(0x11, b, 2))
        return -1;
    n = get16(b);
    if (n == 0 || n > 128 || reg_read(0x12, sig, n))
        return -1;
    *slen = n;
    return 0;
}

/* BMW's driver signs when the iPhone opens Bluetooth iAP and can write its challenge after our start: the chip then
 * signs BMW's (valinet, car 2026-12-15: 2.6 s instead of 1.6, and the iPhone refused it; ours: the Mini 2587 ms, the
 * F15 2614 ms, both aa04). So each signature is checked against the certificate (cp_crypto.c), and the chip signs again when
 * it does not fit or the signing failed, at most SIGN_TRIES times and not after SIGN_AGAIN_MS. The same signature
 * twice that does not fit means that the check is wrong for this chip: it is sent, and the check stays off. */
#define SIGN_TRIES 3
#define SIGN_AGAIN_MS 5000

int acp_sign(const unsigned char* challenge, unsigned clen, unsigned char* sig, unsigned* slen)
{
    unsigned char prev[128];
    const unsigned char* cert;
    unsigned prevn = 0, tries, certn;
    const long long t0 = ms_now();
    int r = -1, fit = -1;
    if (clen == 0 || clen > 128 || acp_cert(&cert, &certn))
        return -1;
    pthread_mutex_lock(&g_m);
    for (tries = 1;; ++tries) {
        r = sign_once(challenge, clen, sig, slen);
        fit = r || g_nocheck ? -1 : acp_signature_fits(cert, certn, challenge, clen, sig, *slen);
        if (!r && fit)
            break;
        if (!r && *slen == prevn && !memcmp(prev, sig, prevn)) {
            g_nocheck = 1;
            say("acp: the same signature twice and it does not fit the certificate: not checked from now on");
            break;
        }
        if (tries == SIGN_TRIES || CP_STOPPING() || ms_now() - t0 >= SIGN_AGAIN_MS)
            break;
        say("acp: signature %u %s: signing again", tries,
            r ? "failed" : "does not fit the certificate (BMW's iPod driver on the chip?)");
        if (!r)
            memcpy(prev, sig, prevn = *slen);
    }
    if (!r)
        say("acp: signed %u bytes in %lld ms, %u time(s), %s", clen, ms_now() - t0, tries,
            fit > 0 ? "checked" : fit < 0 ? "not checked" : "does not fit");
    pthread_mutex_unlock(&g_m);
    return r;
}

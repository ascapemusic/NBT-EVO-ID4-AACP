/* nbt-carplay on iDrive 4: CarPlay by cable. The way to the iPhone: the USB
 * stack's client library, the iPhone's CarPlay configuration, pairing ("Trust") and iAP2 through the USB multiplexor,
 * AirPlay over the iPhone's USB network with a network stack of our own (lwIP). The car's network, firewall and hotspot are
 * not used. Picture and keys go to nbt-aad as without a cable (cp_link.c). Sound and calls (--sound, since 1.7) come over the
 * cable too and go into the car as without one (cp_audio.c, "iDrive 4"); without --sound they take the iPhone's Bluetooth.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * One process per session: the USB, multiplexor and lwIP parts start once and are not made to start again. The service
 * (--usb) runs the program again for the next one.
 */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __QNX__
#include <spawn.h>
#endif
#include "cp.h"
#include "cp_lockdown.h"
#include "cp_usb.h"
#include "cp_wired.h"

extern char** environ;

/* ---- the service ---- */

static pid_t start(char** argv)
{
#ifdef __QNX__
    struct inheritance in;
    memset(&in, 0, sizeof(in));
    in.flags = SPAWN_SETSIGDEF;
    sigemptyset(&in.sigdefault);
    sigaddset(&in.sigdefault, SIGTERM);
    sigaddset(&in.sigdefault, SIGINT);
    return spawn(argv[0], 0, 0, &in, argv, environ);
#else
    const pid_t p = fork();
    if (!p) {
        execv(argv[0], argv);
        _exit(127);
    }
    return p;
#endif
}

int wired_service(int argc, char** argv)
{
    char* args[32];
    int i, quick = 0;
    if (argc > 30)
        return 2;
    for (i = 0; i < argc; ++i)
        args[i] = argv[i];
    args[i++] = (char*)"--usb-session";
    args[i] = 0;
    say("nbt-carplay: CarPlay by cable");
    while (!g_stop) {
        const long long t0 = ms_now();
        long long told = 0, until;
        int st = 0;
        const pid_t p = start(args);
        if (p < 0)
            say("nbt-carplay: no session process: %s", strerror(errno));
        while (p > 0 && !waitpid(p, &st, WNOHANG)) {
            if (g_stop && !told) {
                told = ms_now();
                kill(p, SIGTERM);
            } else if (told && ms_now() - told > 15000) {
                say("nbt-carplay: the session process does not end: killed");
                told = ms_now();
                kill(p, SIGKILL);
            }
            sleep_ms(100);
        }
        if (g_stop)
            break;
        /* an iPhone that cannot be used right now: soon again at first, then every 10 s */
        quick = ms_now() - t0 < 20000 ? quick + 1 : 0;
        if (p > 0 && !WIFEXITED(st))
            say("nbt-carplay: the session process crashed (signal %d)", WTERMSIG(st));
        if (lseek(1, 0, SEEK_CUR) > 1024 * 1024 && !ftruncate(1, 0))   /* the log is in RAM */
            lseek(1, 0, SEEK_SET);
        until = ms_now() + (quick > 4 ? 10000 : 2000);
        while (!g_stop && ms_now() < until)
            sleep_ms(100);
    }
    say("nbt-carplay: over");
    return 0;
}

/* ---- one session ---- */

static struct usb g_usb;
static pid_t g_parent;
static unsigned long long g_send_errors;

static void* watch(void* arg)
{
    (void)arg;
    while (!g_stop) {
        if (airplay_connected())
            airplay_home_poll();
        airplay_night_poll();
        input_poll(ms_now());
        if (usb_gone())
            g_stop = 1;
        if (getppid() != g_parent) {
            say("nbt-carplay: the service is gone: this session ends");
            g_stop = 1;
        }
        const long long ended = airplay_ended_at();   /* once: a new session may set it to 0 at any moment */
        if (ended && ms_now() - ended >= 15000 && !airplay_connected() && !g_stop) {
            say("nbt-carplay: no CarPlay session for 15 s after the iPhone ended one: this run ends");
            g_stop = 1;
        }
        sleep_ms(200);
    }
    return 0;
}

/* 0 = sent, 1 = refused: cp_ncm.c packs it differently (the iPhone 18 Pro, cp_usb.c), -1 = the pipe failed */
static int ncm_send(void* ctx, const unsigned char* block, unsigned n)
{
    const int rc = usb_send(&g_usb.ncm_out, block, n);
    (void)ctx;
    if (rc == 1)
        return 1;
    if (rc) {
        if (++g_send_errors <= 5)
            say("ncm: send of %u bytes failed, status %08x", n, g_usb.ncm_out.status);
        return -1;
    }
    return 0;
}

static void* ncm_rx(void* arg)
{
    static unsigned char b[65536];
    unsigned long long reads = 0, empty = 0, bytes = 0, fin, fout;
    unsigned last_status = 0, logged = 0;
    long long next = ms_now() + 10000;
    (void)arg;
    while (!g_stop && !usb_gone()) {
        unsigned actual = 0;
        const int rc = usb_xfer(&g_usb.ncm_in, b, g_usb.ntb_in + 2048, 1000, &actual);
        if (actual) {
            if (reads++ < 3 && log_verbose())   /* the iPhone's network address is in it */
                hexdump("ncm: transfer in", b, actual < 128 ? actual : 128);
            bytes += actual;
            ncm_input(b, actual);
        } else {
            ++empty;
            if (g_usb.ncm_in.status != last_status && logged < 8) {
                ++logged;
                say("ncm: read ended without data: result %d, status %08x", rc, g_usb.ncm_in.status);
            }
            last_status = g_usb.ncm_in.status;
            if (rc && rc != ETIMEDOUT)
                sleep_ms(100);
        }
        if (ms_now() >= next) {   /* the log is in RAM: once after 10 s, then every minute */
            next = ms_now() + 60000;
            ncm_counts(&fin, &fout);
            say("ncm: %llu transfers in (%llu bytes), %llu empty, frames %llu in / %llu out, %llu send errors; all out: %llu "
                "messages, %llu packets not taken", reads, bytes, empty, fin, fout, g_send_errors, g_out_sent, g_out_refused);
        }
    }
    return 0;
}

static void* ncm_notify(void* arg)
{
    unsigned char b[64];
    unsigned n = 0;
    (void)arg;
    while (!g_stop && !usb_gone()) {
        unsigned actual = 0;
        const int rc = usb_xfer(&g_usb.ncm_int, b, sizeof(b), 1000, &actual);
        if (actual && n++ < 10)
            hexdump("ncm: notification", b, actual);
        else if (!actual && rc && rc != ETIMEDOUT)
            sleep_ms(500);
    }
    return 0;
}

/* the pair record's two keys before the first iPhone asks for "Trust", one step below our priority */
static void* keys_ahead(void* arg)
{
    struct sched_param p;
    int policy;
    (void)arg;
    if (!pthread_getschedparam(pthread_self(), &policy, &p) && p.sched_priority > 1) {
        --p.sched_priority;
        pthread_setschedparam(pthread_self(), policy, &p);
    }
    pair_keys_ahead();
    return 0;
}

int wired_session(void)
{
    struct iap2_carplay cp;
    struct stream* carkit;
    char mac[20];
    pthread_t t;
    int r = -1, sound = 0;
    g_parent = getppid();
    power_guard_start();   /* first: an iPhone may be leaving USB again and again right now (cp_power.c) */
    cp_step_over();
    flag_clear(CP_RAM "trust");   /* from a run that was killed meanwhile */
    flag_clear(CP_RAM "sound");
    flag_clear(PHONE_FILE);
    if (g_opt.audio && !access(NO_SOUND_FILE, F_OK)) {
        say("nbt-carplay: the car refused CarPlay's sound: it stays with the iPhone's Bluetooth until CarPlay's Restart");
        g_opt.audio = g_opt.mic = 0;
    }
    if (!pair_keys_stored())
        pthread_create(&t, 0, keys_ahead, 0);
    if (pthread_create(&t, 0, watch, 0) || link_start())
        return 1;
    if (usb_open(&g_usb, 24 * 3600))
        goto out;
    net_use_cable();
    if (net_init() || pthread_create(&t, 0, ncm_rx, 0))   /* the readers before the first send, as on the NBT */
        goto out;
    if (g_usb.have_int)
        pthread_create(&t, 0, ncm_notify, 0);
    if (g_opt.audio) {   /* before AirPlay: its /info says what the car can play */
        if (audio_start()) {
            say("nbt-carplay: no sound output for CarPlay: sound and calls stay with the car's Bluetooth");
            g_opt.audio = g_opt.mic = 0;
        } else {
            sound = 1;
            say("nbt-carplay: CarPlay's sound and calls come over the cable");
        }
    }
    if (ncm_start(g_usb.mac, g_usb.ncm_out.packet, ncm_send, 0) || airplay_start(AIRPLAY_PORT))
        goto out;
    snprintf(mac, sizeof(mac), "%02x:%02x:%02x:%02x:%02x:%02x", g_usb.mac[0], g_usb.mac[1], g_usb.mac[2],
             g_usb.mac[3], g_usb.mac[4], g_usb.mac[5]);
    memset(&cp, 0, sizeof(cp));
    cp.address = ncm_address();
    cp.port = AIRPLAY_PORT;
    cp.mac = mac;
    cp.public_key = airplay_public_hex();
    cp.source_version = SOURCE_VERSION;
    cp.ncm_interface = g_usb.ncm_ctrl;
    cp_step(STEP_USB, "CarPlay: connecting to the iPhone");
    if (!g_stop && !carkit_connect(&g_usb, &carkit))
        r = iap2_run(carkit, &cp);
out:
    g_stop = 1;
    cp_step_over();
    if (sound)
        audio_stop();
    flag_clear(PHONE_FILE);
    power_guard_stop();
    if (g_usb.mux_dev)
        carkit_close();
    usb_close(&g_usb);   /* before the process ends: nothing of ours stays with the USB stack */
    say("nbt-carplay: cable session over");
    return r ? 1 : 0;
}

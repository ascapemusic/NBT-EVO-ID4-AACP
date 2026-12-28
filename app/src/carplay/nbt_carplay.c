/* nbt_carplay: wired CarPlay on the NBT, one iPhone session (started by native_service when an iPhone is plugged in;
 * docs/CARPLAY.md in github.com/JayJay3071/nbt-android-auto).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 *
 *   USB (cp_usb.c)        the iPhone's CarPlay configuration: multiplexor + NCM
 *   network (cp_ncm.c)    NCM <-> lwIP, IPv6 link-local (step a)
 *   lockdown, iAP2        pairing ("Trust", once), carkit service, identification, authentication with the car's
 *                         chip, CarPlayStartSession (cp_lockdown.c, cp_iap2.c)
 *   AirPlay (step b)      the iPhone connects to port 7000: pairing, auth-setup, streams (cp_airplay.c)
 *   screen (step c)       H.264 into nbt_decoder's FIFO (cp_screen.c)
 *   audio, microphone     the car's audio manager (cp_audio.c, cp_mic.c)
 *   keys                  nbt_knob's key lines -> knob / media HID, Siri (cp_input.c)
 *
 * usage: nbt_carplay [--stop-after usb|iap2|net|airplay|video [--seconds N]] [--pcap FILE] [--dump FILE]
 *                    [--audio-dump DIR] [--no-audio] [--no-mic] [--fps N] [--power MA] [--knob-invert]
 *                    [--state DIR] [--fifo PATH|none] [--input PATH] [--no-telephony] [--name NAME]
 *   --name         what the iPhone calls this car (its CarPlay list, "Use CarPlay with ...?"), 1 to 48 bytes. Without
 *                  it: the first line of carplay.name in the package folder, else as factory CarPlay the car brand
 *                  and the VIN's last five characters ("MINI 12345", VIN from the head unit's diagnostic server,
 *                  cp_vin.c), else the brand alone; see car_name() in cp_airplay.c. The brand: the iDrive menu's
 *                  choice, or on Automatic (the default) the maker from the VIN. Through carplay.args only without
 *                  spaces (native_service splits the line at them); carplay.name takes any text
 *   --read-vin     only read the VIN's end and the car's brand, asking every 5 s for up to 3 minutes, then end
 *                  (boot.sh at every head-unit start, in the background; cp_vin.c car_vin_boot)
 *   --no-telephony leave call audio (audioType telephony) out of what the iPhone is offered. Default again since 1.2:
 *                  offered. Without it iOS offers no CarPlay audio at all (Mini 2026-12-09, two iPhones: music played
 *                  on the iPhone's own speaker, CarPlay missing from its output picker, no media stream; --telephony
 *                  brought the sound back at once). With it, calls go over CarPlay, where the car's own Bluetooth
 *                  phone took the sound for its call connection (093 / 090, car 2026-12-09): silent until the driver
 *                  picks Bluetooth on the iPhone's call screen. --telephony is still accepted (the default)
 *   --power        current offered to the iPhone in iAP2 PowerSourceUpdate, mA (default 500; 0 = no charging).
 *                  Car 2026-12-08, iPhone 16 Pro Max: offered 1000 mA it dropped off USB 0.1 to 60 s into each session;
 *                  0 and 500 mA held (9 and 6+ min)
 *   --stop-after   end N seconds (default 15) after that step worked: usb = configuration and pipes, iap2 =
 *                  CarPlayStartSession sent, net = the iPhone connected to us over NCM, airplay = pairing and the
 *                  screen stream set up, video = 60 frames written
 * Environment (native_service): NBT_AA_MEDIA_OUT (default input_stereo_1), NBT_AA_PROMPT_OUT (prompts while another
 * source plays, e.g. input_stereo_3), NBT_AUX_SOURCE (our main source, default f6), NBT_KNOB_INVERT=1.
 * Exit status: 0 after a session, 1 when it could not start, 2 wrong arguments.
 */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "psa/crypto.h"
#include "cp.h"
#include "cp_lockdown.h"
#include "cp_usb.h"

struct cp_options g_opt;
volatile int g_stop;

static volatile long long g_reached_at;

void cp_reached(int step)
{
    if (g_opt.stop_after == step && !g_reached_at) {
        g_reached_at = ms_now();
        say("nbt_carplay: step reached; ending in %d s (--stop-after)", g_opt.seconds);
    }
}

/* written by nbt_decoder (hardware decoding) when it can go on only from a key frame: after the camera (new stream),
 * a hidden window, a stalled picture. Android Auto answers it in aa_video_capture.cpp. Car 2026-12-09 (CarPlay,
 * --hw, 5 reverse cycles): nobody answered it here, so the picture came back only with the iPhone's next key frame,
 * which cp_screen.c asks for after 3 s of still screen: 0.8 to 3.2 s after the camera instead of at once. */
#define KEYFRAME_REQUEST "/fs/ram3/nbt-aa-native/keyframe.request"

/* Not before the page is on screen again: until then nbt_decoder drops every picture, the key frame too, and asks again
 * only 3 s later. Looked at every 40 ms (2026-12-16: the picture should be back quicker after the reversing camera). */
static void key_frame_poll(void)
{
    if (airplay_connected() && access("/fs/ram3/nbt-aa-hidden", F_OK) != 0 && unlink(KEYFRAME_REQUEST) == 0) {
        airplay_key_frame();
        say("screen: key frame asked for (nbt_decoder's keyframe.request)");
    }
}

static void* watch(void* arg)
{
    (void)arg;
    while (!g_stop) {
        if (airplay_connected())
            airplay_home_poll();
        bt_call_poll(ms_now(), audio_call_on());
        input_poll(ms_now());
        bt_audio_poll(ms_now(), iap2_playing(), audio_media_on());   /* playing, but not over CarPlay (cp_btaddr.c) */
        if (g_reached_at && ms_now() - g_reached_at >= g_opt.seconds * 1000LL) {
            say("nbt_carplay: --stop-after: done");
            g_stop = 1;
        }
        if (usb_gone())
            g_stop = 1;
        /* car 2026-12-09, iPhone 18 Pro: the iPhone closed CarPlay (sends from the car kept failing) and started no
         * new session; the run waited until it was unplugged. Now it ends after 15 s, and native_service starts again */
        if (airplay_ended_at() && ms_now() - airplay_ended_at() >= 15000 && !g_stop) {
            say("nbt_carplay: no CarPlay session for 15 s after the iPhone ended one: this run ends");
            g_stop = 1;
        }
        for (int i = 0; i < 5 && !g_stop; ++i) {
            key_frame_poll();
            sleep_ms(40);
        }
    }
    return 0;
}

static void stopped(int s)
{
    (void)s;
    g_stop = 1;
}

static struct usb g_usb;

static unsigned long long g_send_errors;

static int ncm_send(void* ctx, const unsigned char* block, unsigned n)
{
    const int rc = usb_send(&g_usb.ncm_out, block, n);
    (void)ctx;
    if (rc == 1)
        return 1;   /* refused: cp_ncm.c packs it differently */
    if (rc) {
        if (++g_send_errors <= 5)
            say("ncm: send of %u bytes failed, status %08x", n, g_usb.ncm_out.status);
        return -1;
    }
    return 0;
}

/* NCM in, with what the transfers end with (car 2026-11-23: no frame came from the iPhone; the reads may fail) */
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
            if (reads++ < 6)   /* whole, to read a block format the parser does not know (car 2026-11-24: "ncmx") */
                hexdump("ncm: transfer in", b, actual < 512 ? actual : 512);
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
        if (ms_now() >= next) {
            next = ms_now() + 10000;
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

/* one step below the calling thread's priority: the pair record's keys are made in the background (a session's main
 * thread that has to wait for them lifts this one again: priority inheritance of the key mutex, cp_lockdown.c) */
static void lower_priority(void)
{
    struct sched_param p;
    int policy;
    if (!pthread_getschedparam(pthread_self(), &policy, &p) && p.sched_priority > 1) {
        --p.sched_priority;
        pthread_setschedparam(pthread_self(), policy, &p);
    }
}

static void* keys_ahead(void* arg)
{
    (void)arg;
    lower_priority();
    pair_keys_ahead();
    return 0;
}

static int usage(void)
{
    fprintf(stderr, "usage: nbt_carplay [--stop-after usb|iap2|net|airplay|video [--seconds N]] [--pcap FILE] "
                    "[--dump FILE] [--audio-dump DIR] [--no-audio] [--no-mic] [--fps N] [--power MA] [--knob-invert] "
                    "[--state DIR] [--fifo PATH|none] [--input PATH] [--no-telephony] "
                    "[--bt-address XX:XX:XX:XX:XX:XX|none] [--keep-bt-audio | --hold-bt-audio] [--name NAME]\n"
                    "       nbt_carplay --make-keys [--state DIR]\n"
                    "       nbt_carplay --read-vin\n");
    return 2;
}

int main(int argc, char** argv)
{
    static const char* steps[] = {"", "usb", "iap2", "net", "airplay", "video"};
    struct iap2_carplay cp;
    struct stream* carkit;
    char mac[20];
    static char bt_text[18];
    int bt_none = 0, make_keys = 0, read_vin = 0;
    pthread_t t;
    int i, r;
    setvbuf(stdout, 0, _IOLBF, 0);
    g_opt.width = 1280;
    g_opt.height = 480;
    g_opt.fps = 60;
    g_opt.width_mm = 243;   /* 10.25 inch, 8:3 */
    g_opt.height_mm = 91;
    /* iDrive's "MINI screen" (aa_entry_plugin.cpp), read at every connection; not beside iDrive's split screen */
    g_opt.mini = access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/mini-screen.on", F_OK) == 0 &&
                 access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/split800", F_OK) != 0;
    g_opt.seconds = 15;
    g_opt.state_dir = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay";
    g_opt.fifo = "/fs/ram3/nbt-aa-native/annexb.fifo";
    g_opt.input = "/fs/ram3/nbt-aa-native/input.fifo";
    g_opt.audio = g_opt.mic = 1;
    g_opt.telephony = 1;   /* without telephony iOS offers no CarPlay audio (see --no-telephony) */
    g_opt.bt_audio_drop = 1;   /* the iPhone's Bluetooth audio closed once when it asks (cp_btaddr.c, --keep-bt-audio) */
    g_opt.media_out = getenv("NBT_AA_MEDIA_OUT") ? getenv("NBT_AA_MEDIA_OUT") : "input_stereo_1";
    g_opt.prompt_out = getenv("NBT_AA_PROMPT_OUT");
    g_opt.aux_source = getenv("NBT_AUX_SOURCE") ? (unsigned)strtoul(getenv("NBT_AUX_SOURCE"), 0, 16) : 0xf6;
    g_opt.knob_invert = getenv("NBT_KNOB_INVERT") && !strcmp(getenv("NBT_KNOB_INVERT"), "1");
    g_opt.power_ma = 100;   /* 1000 dropped the iPhone off USB (see --power above) */
    for (i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : 0;
        if (!strcmp(a, "--stop-after") && v) {
            unsigned k;
            for (k = 1; k < sizeof(steps) / sizeof(steps[0]) && strcmp(v, steps[k]); ++k) {
            }
            if (k == sizeof(steps) / sizeof(steps[0]))
                return usage();
            g_opt.stop_after = (int)k;
            ++i;
        } else if (!strcmp(a, "--seconds") && v) {
            g_opt.seconds = atoi(v);
            ++i;
        } else if (!strcmp(a, "--pcap") && v) {
            g_opt.pcap = v;
            ++i;
        } else if (!strcmp(a, "--dump") && v) {
            g_opt.dump = v;
            ++i;
        } else if (!strcmp(a, "--audio-dump") && v) {
            g_opt.audio_dump = v;
            ++i;
        } else if (!strcmp(a, "--state") && v) {
            g_opt.state_dir = v;
            ++i;
        } else if (!strcmp(a, "--fifo") && v) {
            g_opt.fifo = strcmp(v, "none") ? v : 0;
            ++i;
        } else if (!strcmp(a, "--input") && v) {
            g_opt.input = v;
            ++i;
        } else if (!strcmp(a, "--fps") && v) {
            g_opt.fps = atoi(v);
            ++i;
        } else if (!strcmp(a, "--power") && v) {
            g_opt.power_ma = atoi(v);
            ++i;
        } else if (!strcmp(a, "--name") && v) {
            if (!*v || strlen(v) > 48)
                return usage();
            g_opt.name = v;
            ++i;
        } else if (!strcmp(a, "--no-audio"))
            g_opt.audio = g_opt.mic = 0;
        else if (!strcmp(a, "--no-mic"))
            g_opt.mic = 0;
        else if (!strcmp(a, "--telephony"))
            g_opt.telephony = 1;
        else if (!strcmp(a, "--no-telephony"))
            g_opt.telephony = 0;
        else if (!strcmp(a, "--no-call-updates"))
            g_opt.no_call_updates = 1;
        else if (!strcmp(a, "--keep-bt-audio"))
            g_opt.bt_audio_drop = 0;
        else if (!strcmp(a, "--hold-bt-audio"))
            g_opt.bt_audio_drop = 2;
        else if (!strcmp(a, "--bt-address") && v) {
            /* the car's own Bluetooth address instead of BDADDR_FILE's (XX:XX:XX:XX:XX:XX), or "none": a made-up one
             * (as up to 1.3), see cp_btaddr.c */
            if (!strcmp(v, "none"))
                bt_none = 1;
            else if (bt_address_parse(v, g_opt.bt_mac, bt_text))
                return usage();
            else
                g_opt.bt_address = bt_text;
            ++i;
        }
        else if (!strcmp(a, "--calls") && v) {
            /* test 2026-12-09: full | refuse | refuse-error | format-only | latency-only | refuse-cellular */
            static const char* const names[] = {"full", "refuse", "refuse-error", "format-only", "latency-only", "refuse-cellular"};
            int k;
            for (k = 0; k < 6 && strcmp(v, names[k]); ++k) {
            }
            if (k == 6)
                return usage();
            g_opt.calls = k;
            ++i;
        }
        else if (!strcmp(a, "--knob-invert"))
            g_opt.knob_invert = 1;
        else if (!strcmp(a, "--make-keys"))   /* boot.sh: the pair record's two keys when missing, then end */
            make_keys = 1;
        else if (!strcmp(a, "--read-vin"))   /* boot.sh: the car's VIN end and brand (cp_vin.c), then end */
            read_vin = 1;
        else
            return usage();
    }
    if (g_opt.fps < 15 || g_opt.fps > 60 || g_opt.seconds < 0 || g_opt.power_ma < 0 || g_opt.power_ma > 2400)
        return usage();
    signal(SIGTERM, stopped);
    signal(SIGINT, stopped);
    signal(SIGPIPE, SIG_IGN);
    if (read_vin) {   /* nothing else: no chip, no USB, no keys */
        lower_priority();
        say("nbt_carplay: --read-vin");
        return car_vin_boot() ? 1 : 0;
    }
    if (make_keys) {   /* nothing else: no chip, no USB, no VIN */
        lower_priority();
        say("nbt_carplay: --make-keys, state in %s", g_opt.state_dir);
        if (cp_random_init() || psa_crypto_init() != PSA_SUCCESS)
            return 1;
        return pair_keys_ahead() ? 1 : 0;
    }
    say("nbt_carplay: %dx%d at %d fps, state in %s%s%s", g_opt.width, g_opt.height, g_opt.fps, g_opt.state_dir,
        g_opt.stop_after ? ", stop after " : "", g_opt.stop_after ? steps[g_opt.stop_after] : "");
    if (bt_none)
        say("nbt_carplay: car Bluetooth address not given to the iPhone (--bt-address none)");
    else if (g_opt.bt_address)
        say("nbt_carplay: car Bluetooth address %s (--bt-address)", g_opt.bt_address);
    else if (!bt_address_read(BDADDR_FILE, g_opt.bt_mac, bt_text)) {
        g_opt.bt_address = bt_text;
        say("nbt_carplay: car Bluetooth address %s (%s)", g_opt.bt_address, BDADDR_FILE);
    } else
        say("nbt_carplay: no car Bluetooth address in %s, the iPhone gets a made-up one", BDADDR_FILE);
    (void)car_name();   /* decided and logged here, before any thread */
    if (g_opt.calls || !g_opt.telephony) {
        static const char* const calls[] = {"full", "refuse", "refuse-error", "format-only", "latency-only", "refuse-cellular"};
        say("nbt_carplay: call audio %s", g_opt.telephony ? calls[g_opt.calls] : "not offered (--no-telephony)");
    }
    if (cp_random_init() || psa_crypto_init() != PSA_SUCCESS) {
        say("nbt_carplay: no random numbers");
        return 1;
    }
    power_guard_start();   /* first: an iPhone may be leaving USB again and again right now */
    if (!pair_keys_stored())   /* a car's first iPhone: the keys meanwhile, not after "Trust" */
        pthread_create(&t, 0, keys_ahead, 0);
    if (acp_open()) {
        say("nbt_carplay: the authentication chip does not answer");
        return 1;
    }
    airplay_identity();
    if (pthread_create(&t, 0, watch, 0))
        return 1;
    if (usb_open(&g_usb, 60))
        return 1;
    if (g_opt.pcap)
        ncm_pcap(g_opt.pcap);
    /* the readers before the first send (2026-12-11): the iPhone's "connected" notification and its first frames were
     * read only after that send had failed (see ncm_send) */
    if (net_init() || pthread_create(&t, 0, ncm_rx, 0))
        return 1;
    if (g_usb.have_int)
        pthread_create(&t, 0, ncm_notify, 0);
    if (ncm_start(g_usb.mac, ncm_send, 0))
        return 1;
    cp_reached(STOP_USB);
    if (airplay_start(AIRPLAY_PORT))
        return 1;
    if (g_opt.audio)
        audio_start();
    input_start();
    snprintf(mac, sizeof(mac), "%02x:%02x:%02x:%02x:%02x:%02x", g_usb.mac[0], g_usb.mac[1], g_usb.mac[2],
             g_usb.mac[3], g_usb.mac[4], g_usb.mac[5]);
    memset(&cp, 0, sizeof(cp));
    cp.address = ncm_address();
    cp.port = AIRPLAY_PORT;
    cp.mac = mac;
    cp.public_key = airplay_public_hex();
    cp.source_version = SOURCE_VERSION;
    cp.ncm_interface = g_usb.ncm_ctrl;
    r = -1;
    if (!g_stop && !carkit_connect(&g_usb, &carkit))
        r = iap2_run(carkit, &cp);
    g_stop = 1;
    carkit_close();
    audio_stop();
    usb_close(&g_usb);
    power_guard_stop();
    say("nbt_carplay: over");
    return r ? 1 : 0;
}

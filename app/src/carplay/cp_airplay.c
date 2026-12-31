/* nbt_carplay: the AirPlay receiver CarPlay talks to (step b), as xcertplay (GPL-3.0, github.com/shilapi/xcertplay).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * After CarPlayStartSession (iAP2 4301: our address, port 7000 and Ed25519 key) the iPhone connects over the NCM link:
 *   GET /info              what we are: screen 1280x480, knob, audio formats, HID devices (binary plist)
 *   POST /pair-setup       SRP-6a (PIN 3939), Ed25519 identities exchanged (TLV8); the iPhone's key is kept
 *   POST /pair-verify      X25519 + Ed25519: the shared secret; from then on the control connection is encrypted
 *                          (ChaCha20-Poly1305 frames {u16 LE length, ciphertext, tag}, counters as nonces)
 *   POST /auth-setup       the car's authentication chip signs SHA-1(our X25519 key | the iPhone's), AES-CTR
 *   SETUP (no streams)     timing (NTP-like, UDP) and event ports; enabled features
 *   SETUP streams          screen 110 (TCP), audio 100 / 101 (UDP); per stream keys from the shared secret
 *   RECORD, TEARDOWN, POST /command (modes, UI requests), POST /feedback (audio clocks)
 * The event connection (we listen, the iPhone connects) carries our commands: HID reports (knob, media keys), Siri,
 * key frame requests.
 */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "cp.h"
#include "cp_bplist.h"
#include "cp_crypto.h"
#include "cp_oem_icon.h"

#define MAIN_UUID "e5f7a68d-7b0f-4305-984b-974f677a150b"
#define DEVICE_ID "02:00:00:00:00:02"
#define BT_ID "02:00:00:00:00:01"
#define FEATURES 0x615653aee2ULL
#define PLIST "application/x-apple-binary-plist"

/* ---- our identity (persistent: state file airplay-identity) and the iPhones paired with us (airplay-pairings) ---- */

static unsigned char g_seed[32], g_secret[64], g_public[32];
static char g_pairing_id[40], g_public_hex[65];

int airplay_identity(void)
{
    char b[256], hex[65];
    unsigned i;
    const int n = state_read("airplay-identity", b, sizeof(b) - 1);
    if (n > 0) {
        b[n] = 0;
        if (sscanf(b, "seed=%64s\nid=%39s", hex, g_pairing_id) == 2 && strlen(hex) == 64) {
            for (i = 0; i < 32; ++i) {
                unsigned v;
                sscanf(hex + 2 * i, "%2x", &v);
                g_seed[i] = (unsigned char)v;
            }
            goto keys;
        }
    }
    cp_random(g_seed, 32);
    {
        unsigned char r[16];
        cp_random(r, 16);
        r[6] = (unsigned char)((r[6] & 0x0f) | 0x40);
        r[8] = (unsigned char)((r[8] & 0x3f) | 0x80);
        sprintf(g_pairing_id, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", r[0], r[1],
                r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10], r[11], r[12], r[13], r[14], r[15]);
    }
    tohex(hex, g_seed, 32);
    snprintf(b, sizeof(b), "seed=%s\nid=%s\n", hex, g_pairing_id);
    state_write("airplay-identity", b, (unsigned)strlen(b));
    say("airplay: new identity %s", g_pairing_id);
keys:
    ed25519_keys(g_seed, g_secret, g_public);
    tohex(g_public_hex, g_public, 32);
    say("airplay: identity %s, key %.16s...", g_pairing_id, g_public_hex);
    return 0;
}

const char* airplay_public_hex(void)
{
    return g_public_hex;
}

#define MAX_PAIRINGS 16
static struct {
    char id[64];
    unsigned char key[32];
} g_pairings[MAX_PAIRINGS];
static unsigned g_npairings;
static int g_pairings_loaded;
static pthread_mutex_t g_pair_m = PTHREAD_MUTEX_INITIALIZER;   /* the three above: each connection has a thread */

static void pairings_load(void)
{
    char b[4096], *line, *save = 0;
    const int n = state_read("airplay-pairings", b, sizeof(b) - 1);
    g_pairings_loaded = 1;
    if (n <= 0)
        return;
    b[n] = 0;
    for (line = strtok_r(b, "\n", &save); line && g_npairings < MAX_PAIRINGS; line = strtok_r(0, "\n", &save)) {
        char id[64], hex[65];
        unsigned i;
        if (sscanf(line, "%63s %64s", id, hex) != 2 || strlen(hex) != 64)
            continue;
        snprintf(g_pairings[g_npairings].id, sizeof(g_pairings[0].id), "%s", id);
        for (i = 0; i < 32; ++i) {
            unsigned v;
            sscanf(hex + 2 * i, "%2x", &v);
            g_pairings[g_npairings].key[i] = (unsigned char)v;
        }
        ++g_npairings;
    }
}

static int pairing_key(const char* id, unsigned char key[32])   /* 0 = known */
{
    unsigned i;
    int r = -1;
    pthread_mutex_lock(&g_pair_m);
    if (!g_pairings_loaded)
        pairings_load();
    for (i = 0; i < g_npairings && r; ++i)
        if (!strcmp(g_pairings[i].id, id)) {
            memcpy(key, g_pairings[i].key, 32);
            r = 0;
        }
    pthread_mutex_unlock(&g_pair_m);
    return r;
}

static void pairing_save(const char* id, const unsigned char key[32])
{
    char b[4096], hex[65];
    unsigned i, at = 0, slot;
    pthread_mutex_lock(&g_pair_m);
    if (!g_pairings_loaded)
        pairings_load();
    for (slot = 0; slot < g_npairings && strcmp(g_pairings[slot].id, id); ++slot) {
    }
    if (slot == g_npairings) {
        if (g_npairings == MAX_PAIRINGS) {   /* the oldest goes */
            memmove(g_pairings, g_pairings + 1, sizeof(g_pairings[0]) * (MAX_PAIRINGS - 1));
            slot = MAX_PAIRINGS - 1;
        } else
            ++g_npairings;
    }
    snprintf(g_pairings[slot].id, sizeof(g_pairings[0].id), "%s", id);
    memcpy(g_pairings[slot].key, key, 32);
    for (i = 0; i < g_npairings; ++i) {
        tohex(hex, g_pairings[i].key, 32);
        at += (unsigned)snprintf(b + at, sizeof(b) - at, "%s %s\n", g_pairings[i].id, hex);
    }
    state_write("airplay-pairings", b, at);
    pthread_mutex_unlock(&g_pair_m);
}

/* ---- TLV8 ---- */

/* the value of a type (fragments of 255 bytes joined); its length, -1 = not there */
static int tlv_get(const unsigned char* b, unsigned n, unsigned type, unsigned char* out, unsigned size)
{
    unsigned at = 0, len = 0;
    int found = 0, last = -1;
    while (at + 2 <= n) {
        const unsigned t = b[at], l = b[at + 1];
        if (at + 2 + l > n)
            break;
        if (t == type) {
            if (!(found && last == (int)type))
                len = 0;   /* a new item of this type: the last one wins, as xcertplay */
            if (len + l > size)
                return -1;
            memcpy(out + len, b + at + 2, l);
            len += l;
            found = 1;
        }
        last = (int)t;
        at += 2 + l;
    }
    return found ? (int)len : -1;
}

static void tlv_put(unsigned char* b, unsigned* at, unsigned type, const unsigned char* v, unsigned n)
{
    unsigned off = 0;
    do {
        const unsigned k = n - off > 255 ? 255 : n - off;
        b[(*at)++] = (unsigned char)type;
        b[(*at)++] = (unsigned char)k;
        memcpy(b + *at, v + off, k);
        *at += k;
        off += k;
    } while (off < n);
}

static void tlv_byte(unsigned char* b, unsigned* at, unsigned type, unsigned v)
{
    const unsigned char x = (unsigned char)v;
    tlv_put(b, at, type, &x, 1);
}

enum { T_METHOD = 0, T_ID = 1, T_SALT = 2, T_KEY = 3, T_PROOF = 4, T_DATA = 5, T_STATE = 6, T_ERROR = 7, T_SIG = 10 };

/* ---- one session (the control connection) ---- */

struct cipher {
    unsigned char key_read[32], key_write[32];
    unsigned long long n_read, n_write;
};

struct session {
    int s;
    struct net_addr peer;
    /* pair-setup */
    struct srp srp;
    int srp_ready;
    unsigned char K[64];
    int have_K;
    /* pair-verify */
    unsigned char eph_secret[32], eph_public[32], peer_eph[32], shared[32], verify_key[32];
    int have_shared;
    /* control encryption */
    int encrypted, encrypt_next;
    struct cipher c;
    /* event connection */
    int ev_listen, ev_s;
    struct cipher ev;
    unsigned ev_cseq;
    unsigned ev_sent, ev_answered;   /* g_m: our messages on ev_s, and the iPhone's answers to them */
    int ev_dead;                     /* g_m: a send on the event connection failed: no more sends */
    unsigned ev_users;               /* g_m: sends in flight on ev_s (the event thread waits for 0) */
    pthread_mutex_t ev_tx;           /* one send at a time: the order of frames, nonces and CSeq */
    int ev_broken;                   /* ev_tx: half a frame may be out, nothing may follow it */
    pthread_t ev_thread;
    int ev_thread_on;
    /* timing */
    int ntp_s;
    unsigned short ntp_peer_port;
    pthread_t ntp_rx, ntp_tx;
    int ntp_on;
    /* streams */
    volatile int drop;   /* airplay_drop, session_claim, session_enter: this connection is to end */
    long long since;     /* ms_now() when it was opened */
    long long claimed;         /* g_m: when it became THE session */
    volatile int clock_seen;   /* the iPhone has answered our clock requests, one a second */
    int screen, audio[3], mic_pending;
    int iap_air;         /* iAP2 may come into this session (cp_iap2_air.c) */
    struct net_addr mic_to;
    unsigned char mic_key[32];
    int mic_codec, mic_rate, mic_channels, mic_frames, mic_call;
    int keepalive_s;
    unsigned char raw[1 << 17], plain[1 << 18];         /* control connection: received, decrypted */
    unsigned char ev_raw[1 << 16], ev_plain[1 << 16];   /* event connection */
    volatile int closing;
    unsigned number;     /* 1, 2, ... */
    struct session* older;   /* g_m: the list of open connections, from g_newest on */
};

/* g_cur, g_newest, and of each session ev_s, ev_sent, ev_answered, ev_dead, ev_users. Never held while something is sent */
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_ev_idle = PTHREAD_COND_INITIALIZER;   /* with g_m: a session's ev_users reached 0 */
static struct session* g_cur;
static struct session* g_newest;
static unsigned g_sessions;

/* ---- encrypted frames: {u16 LE length, ciphertext, 16-byte tag}, AAD = the length, nonce = counter ---- */

static unsigned char* seal_frames(struct cipher* c, const unsigned char* in, unsigned n, unsigned* out_n)
{
    const unsigned frames = n ? (n + 0x3fff) / 0x4000 : 1;
    unsigned char* out = (unsigned char*)malloc(n + frames * 18);
    unsigned off = 0, at = 0;
    if (!out)
        return 0;
    do {
        unsigned char nonce[12];
        const unsigned k = n - off > 0x4000 ? 0x4000 : n - off;
        put16le(out + at, k);
        nonce_counter(nonce, c->n_write++);
        aead_seal(c->key_write, nonce, out + at, 2, in + off, k, out + at + 2);
        at += 2 + k + 16;
        off += k;
    } while (off < n);
    *out_n = at;
    return out;
}

/* whole frames from buf (moved out of it) into plain; -1 = not authentic */
static int open_frames(struct cipher* c, unsigned char* buf, unsigned* bufn, unsigned char* plain, unsigned* plainn,
                       unsigned plain_size)
{
    unsigned at = 0;
    while (*bufn - at >= 2) {
        const unsigned k = get16le(buf + at);
        unsigned char nonce[12];
        if (*bufn - at < 2 + k + 16)
            break;
        if (*plainn + k > plain_size)
            return -1;
        nonce_counter(nonce, c->n_read++);
        if (aead_open(c->key_read, nonce, buf + at, 2, buf + at + 2, k + 16, plain + *plainn))
            return -1;
        *plainn += k;
        at += 2 + k + 16;
    }
    memmove(buf, buf + at, *bufn - at);
    *bufn -= at;
    return 0;
}

/* ---- RTSP messages ---- */

struct request {
    char method[16], path[128], protocol[16];
    unsigned cseq;
    int has_cseq;
    const unsigned char* body;
    unsigned body_n;
};

/* one whole request at the start of buf: its length, 0 = not complete yet, -1 = garbage */
static int parse_request(const unsigned char* buf, unsigned n, struct request* r)
{
    const char* end = 0;
    unsigned i, head, clen = 0;
    char line[512];
    for (i = 0; i + 3 < n; ++i)
        if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
            end = (const char*)buf + i;
            break;
        }
    if (!end)
        return n > 16384 ? -1 : 0;
    head = (unsigned)(end - (const char*)buf) + 4;
    memset(r, 0, sizeof(*r));
    {
        const char* p = (const char*)buf;
        while (p < end) {
            const char* e = p;
            unsigned k;
            while (e < end && *e != '\r')
                ++e;
            k = (unsigned)(e - p) < sizeof(line) - 1 ? (unsigned)(e - p) : sizeof(line) - 1;
            memcpy(line, p, k);
            line[k] = 0;
            if (p == (const char*)buf) {
                if (sscanf(line, "%15s %127s %15s", r->method, r->path, r->protocol) < 2)
                    return -1;
                if (!r->protocol[0])
                    strcpy(r->protocol, "RTSP/1.0");
            } else if (!strncasecmp(line, "content-length:", 15))
                clen = (unsigned)strtoul(line + 15, 0, 10);
            else if (!strncasecmp(line, "cseq:", 5)) {
                r->cseq = (unsigned)strtoul(line + 5, 0, 10);
                r->has_cseq = 1;
            }
            p = e + 2;
        }
    }
    if (clen > 4 * 1024 * 1024)
        return -1;
    if (n < head + clen)
        return 0;
    r->body = buf + head;
    r->body_n = clen;
    return (int)(head + clen);
}

struct response {
    int status;
    const char* type;
    unsigned char* body;   /* malloc'ed or 0 */
    unsigned body_n;
};

static unsigned char* build_response(const struct request* q, const struct response* a, unsigned* n)
{
    char head[512];
    int k = snprintf(head, sizeof(head), "%s %d %s\r\n", q->protocol, a->status,
                     a->status == 200 ? "OK" : a->status == 400 ? "Bad Request" : a->status == 403 ? "Forbidden" : a->status == 404 ? "Not Found"
                                                                                                  : "Internal Server Error");
    unsigned char* out;
    if (a->type)
        k += snprintf(head + k, sizeof(head) - k, "Content-Type: %s\r\n", a->type);
    if (q->has_cseq)
        k += snprintf(head + k, sizeof(head) - k, "CSeq: %u\r\n", q->cseq);
    k += snprintf(head + k, sizeof(head) - k, "Content-Length: %u\r\n\r\n", a->body_n);
    out = (unsigned char*)malloc((unsigned)k + a->body_n);
    if (!out)
        return 0;
    memcpy(out, head, (unsigned)k);
    if (a->body_n)
        memcpy(out + k, a->body, a->body_n);
    *n = (unsigned)k + a->body_n;
    return out;
}

static void plist_answer(struct response* a, struct bp* v)
{
    a->body = bp_encode(v, &a->body_n);
    a->type = PLIST;
    if (!a->body)
        a->status = 500;
    bp_free(v);
}

static void log_plist(const char* what, const struct bp* v)
{
    char b[1200];
    bp_print(v, b, sizeof(b));
    say("airplay: %s %s", what, b);
}

/* ---- /info ---- */

static struct bp* hid_device(unsigned uid, const char* name, const unsigned char* descriptor, unsigned n)
{
    struct bp* d = bp_dict();
    char id[16];
    snprintf(id, sizeof(id), "%x", uid);
    bp_set(d, "hidProductID", bp_int(1));
    bp_set(d, "hidVendorID", bp_int(2));
    bp_set(d, "hidCountryCode", bp_int(0));
    bp_set(d, "uuid", bp_str(id));
    bp_set(d, "name", bp_str(name));
    bp_set(d, "displayUUID", bp_str(MAIN_UUID));
    bp_set(d, "hidDescriptor", bp_data(descriptor, n));
    return d;
}

/* HID report descriptors as xcertplay's (AirPlayHid.kt): knob {buttons select / home / back, x, y, wheel}; media
 * (one byte: 1 play, 2 pause, 3 play/pause, 4 next, 5 previous, 6 ...); telephony (one byte) */
static const unsigned char KNOB_DESCRIPTOR[] = {
    0x05, 0x01, 0x09, 0x08, 0xa1, 0x01, 0x05, 0x09, 0x09, 0x01, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81,
    0x02, 0x05, 0x0c, 0x0a, 0x23, 0x02, 0x0a, 0x24, 0x02, 0x95, 0x02, 0x81, 0x02, 0x95, 0x05, 0x81, 0x01, 0x05, 0x01,
    0x09, 0x01, 0xa1, 0x00, 0x09, 0x30, 0x09, 0x31, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02, 0xc0,
    0x09, 0x38, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06, 0xc0};
static const unsigned char MEDIA_DESCRIPTOR[] = {
    0x05, 0x0c, 0x09, 0x01, 0xa1, 0x01, 0x15, 0x00, 0x25, 0x06, 0x05, 0x0c, 0x0a, 0x00, 0x00, 0x0a, 0xb0, 0x00, 0x0a,
    0xb1, 0x00, 0x0a, 0xcd, 0x00, 0x0a, 0xb5, 0x00, 0x0a, 0xb6, 0x00, 0x0a, 0x9e, 0x02, 0x75, 0x08, 0x95, 0x01, 0x81,
    0x00, 0xc0};
static const unsigned char PHONE_DESCRIPTOR[] = {
    0x05, 0x0b, 0x09, 0x07, 0xa1, 0x01, 0x15, 0x00, 0x25, 0x11, 0x05, 0x0b, 0x09, 0x00, 0x09, 0x20, 0x09, 0x21,
    0x09, 0x26, 0x09, 0x2f, 0x09, 0xb0, 0x09, 0xb1, 0x09, 0xb2, 0x09, 0xb3, 0x09, 0xb4, 0x09, 0xb5, 0x09, 0xb6,
    0x09, 0xb7, 0x09, 0xb8, 0x09, 0xb9, 0x09, 0xba, 0x09, 0xbb, 0x05, 0x07, 0x09, 0x2a, 0x75, 0x08, 0x95, 0x01,
    0x81, 0x00, 0xc0};

static struct bp* resource(int id)
{
    struct bp* r = bp_dict();
    bp_set(r, "resourceID", bp_int(id));
    bp_set(r, "transferType", bp_int(1));
    bp_set(r, "transferPriority", bp_int(100));
    bp_set(r, "takeConstraint", bp_int(100));
    bp_set(r, "borrowConstraint", bp_int(100));
    bp_set(r, "unborrowConstraint", bp_int(100));
    return r;
}

static struct bp* app_state(int id, const char* key, long long v, int boolean)
{
    struct bp* a = bp_dict();
    bp_set(a, "appStateID", bp_int(id));
    bp_set(a, key, boolean ? bp_bool((int)v) : bp_int(v));
    return a;
}

static void latency(struct bp* list, int type, const char* audio_type)
{
    struct bp* e = bp_add(list, bp_dict());
    bp_set(e, "type", bp_int(type));
    if (audio_type)
        bp_set(e, "audioType", bp_str(audio_type));
    bp_set(e, "inputLatencyMicros", bp_int(0));
    bp_set(e, "outputLatencyMicros", bp_int(0));
}

static void format(struct bp* list, int type, const char* audio_type, unsigned long long out, unsigned long long in)
{
    struct bp* e = bp_add(list, bp_dict());
    bp_set(e, "type", bp_int(type));
    bp_set(e, "audioType", bp_str(audio_type));
    bp_set(e, "audioOutputFormats", bp_uint(out));
    if (in)
        bp_set(e, "audioInputFormats", bp_uint(in));
}

/* LPCM format bits (xcertplay CarPlayAudioFormats, wired): bit 2+2i mono / 3+2i stereo for 8, 16, 24, 32, 44.1 kHz,
 * 14 / 15 for 48 kHz. Assistant mono 24-48 kHz, navigation / alerts mono or stereo 44.1 / 48 kHz, telephony mono
 * 8-24 kHz, media stereo 44.1 / 48 kHz, microphone mono 8 / 16 kHz. No AAC (type 102): nothing here decodes it. */
#define F_ASSISTANT 0x4540ULL
#define F_NAVIGATION 0xcc00ULL
#define F_PHONE 0x54ULL
#define F_MEDIA 0x8800ULL
#define F_MIC 0x14ULL
/* wireless (xcertplay's wireless table): Opus mono 16 / 24 / 48 kHz (bits 28 - 30), music AAC-LC stereo (22, 23) as stream
 * 102; stream 100's media stays LPCM */
#define F_W_ASSISTANT 0x60000000ULL
#define F_W_NAVIGATION 0x40000000ULL
#define F_W_PHONE 0x70000000ULL
#define F_W_MIC 0x10000000ULL
#define F_W_MEDIA_AAC 0xc00000ULL

#define PKG_FOLDER CP_FOLDER
#include "cp_brand_icons.h"

/* The car brand (iDrive menu "Car brand", aa_entry_plugin.cpp): car.brand in the package folder, "bmw",
 * "mini" or "rr"; none = BMW. It is the name the iPhone shows when there is no other (car_name()) and
 * picks the Home icon's picture and the label under it. Decided once per run (one run = one session) by car_name(),
 * from main() before any thread, so a new choice shows from the next connection. */
static const struct {
    const char* label;
    const char* icon;
} BRANDS[] = {
    {"BMW", PKG_FOLDER "carplay-icon.png"},
    {"MINI", PKG_FOLDER "carplay-icon-mini.png"},
    {"Rolls-Royce", PKG_FOLDER "carplay-icon-rr.png"},
};

/* the brand chosen in iDrive: 0 BMW, 1 MINI, 2 Rolls-Royce, -1 none */
static int brand_chosen(void)
{
    char b[8];
    const int n = file_read(PKG_FOLDER "car.brand", b, sizeof(b) - 1);
    if (n <= 0)
        return -1;
    b[n] = 0;
    return !strncmp(b, "mini", 4) ? 1 : !strncmp(b, "rr", 2) ? 2 : !strncmp(b, "bmw", 3) ? 0 : -1;
}

static int g_brand = -1;   /* decided by car_name() */

static unsigned car_brand(void)
{
    if (g_brand < 0)
        (void)car_name();
    return g_brand < 0 ? 0u : (unsigned)g_brand;
}

/* What the iPhone calls this car: its CarPlay list (Settings > General > CarPlay) and "Use CarPlay with ...?" (iAP2
 * identification Name, AirPlay /info name). --name (nbt_carplay_id4.c: the car's own Bluetooth name), else the first line
 * of carplay.name in the package folder (1 to 48 bytes of text, UTF-8), else the car brand.
 * Decided at the first call, from main() before any thread (one run = one session, so a new choice shows from the next
 * connection, as the brand's icon), and logged then. */

/* 1 = s holds 1 to 48 bytes of well-formed UTF-8 (no overlongs, surrogates or above U+10FFFF), without NUL, other
 * control characters or DEL: a name the iAP2 identification and the AirPlay plist carry as it is. A Windows file saved
 * as "Unicode" (UTF-16, NULs) or in ANSI (lone bytes 80-FF) fails. */
static int name_ok(const char* s, unsigned n)
{
    unsigned i = 0;
    if (n < 1 || n > 48)
        return 0;
    while (i < n) {
        const unsigned char c = (unsigned char)s[i];
        unsigned need, cp, k;
        if (c < 0x80) {
            if (c < 0x20 || c == 0x7f)
                return 0;
            ++i;
            continue;
        }
        if (c >= 0xc2 && c <= 0xdf)
            need = 1, cp = c & 0x1f;
        else if (c >= 0xe0 && c <= 0xef)
            need = 2, cp = c & 0x0f;
        else if (c >= 0xf0 && c <= 0xf4)
            need = 3, cp = c & 0x07;
        else
            return 0;
        if (i + need >= n)   /* cut short */
            return 0;
        for (k = 1; k <= need; ++k) {
            const unsigned char d = (unsigned char)s[i + k];
            if ((d & 0xc0) != 0x80)
                return 0;
            cp = cp << 6 | (d & 0x3f);
        }
        if ((need == 2 && (cp < 0x800 || (cp >= 0xd800 && cp <= 0xdfff))) || (need == 3 && (cp < 0x10000 || cp > 0x10ffff)))
            return 0;
        i += need + 1;
    }
    return 1;
}

static void decide_brand(void)
{
    const int chosen = brand_chosen();
    g_brand = chosen < 0 ? 0 : chosen;
    say("nbt_carplay: car brand %s%s", BRANDS[g_brand].label, chosen < 0 ? "" : ", set in iDrive");
}

const char* car_name(void)
{
    static char file[64];
    static const char* name;
    if (name)
        return name;
    if (g_opt.name) {
        if (name_ok(g_opt.name, (unsigned)strlen(g_opt.name)))
            name = g_opt.name;
        else
            say("nbt_carplay: --name ignored, not 1 to 48 bytes of UTF-8 text");
    }
    if (!name) {
        int n = file_read(PKG_FOLDER "carplay.name", file, sizeof(file) - 1);
        char* s = file;
        if (n > 0) {
            if (memchr(file, 0, (unsigned)n))   /* UTF-16 */
                n = 0;
            file[n] = 0;
            if (!memcmp(s, "\xef\xbb\xbf", 3))   /* the UTF-8 mark a Windows editor may put first */
                s += 3;
            s[strcspn(s, "\r\n")] = 0;
            while (*s == ' ' || *s == '\t')
                ++s;
            for (n = (int)strlen(s); n && (s[n - 1] == ' ' || s[n - 1] == '\t'); --n)
                s[n - 1] = 0;
            if (name_ok(s, (unsigned)n))
                name = s;
            else
                say("nbt_carplay: %scarplay.name ignored, its first line is not 1 to 48 bytes of UTF-8 text", PKG_FOLDER);
        }
    }
    decide_brand();
    if (!name)
        name = BRANDS[g_brand].label;
    say("nbt_carplay: the iPhone calls this car \"%s\"", log_name(name));
    return name;
}

static struct bp* info_plist(void)
{
    struct bp* d = bp_dict();
    struct bp *modes, *list, *disp, *area, *safe;
    int mini;
    const int w = g_opt.wireless;
    const unsigned long long mic = !g_opt.mic ? 0 : w ? F_W_MIC : F_MIC;
    const unsigned long long assistant = w ? F_W_ASSISTANT : F_ASSISTANT, navigation = w ? F_W_NAVIGATION : F_NAVIGATION;
    bp_set(d, "sourceVersion", bp_str(SOURCE_VERSION));
    bp_set(d, "features", bp_uint(FEATURES));
    bp_set(d, "statusFlags", bp_int(4));
    bp_set(d, "model", bp_str("NBT"));
    bp_set(d, "manufacturer", bp_str("BMW"));
    bp_set(d, "deviceID", bp_str(g_opt.device_id ? g_opt.device_id : DEVICE_ID));
    list = bp_set(d, "bluetoothIDs", bp_array());
    /* the car's real one (cp_btaddr.c), so the iPhone pairs this CarPlay car with its Bluetooth car (car 2026-12-10) */
    bp_add(list, bp_str(g_opt.bt_address ? g_opt.bt_address : BT_ID));
    bp_set(d, "name", bp_str(car_name()));
    bp_set(d, "rightHandDrive", bp_bool(g_opt.right_hand_drive));   /* the dock on the driver's side */
    bp_set(d, "keepAliveLowPower", bp_bool(0));
    bp_set(d, "keepAliveSendStatsAsBody", bp_bool(0));
    modes = bp_set(d, "modes", bp_dict());
    list = bp_set(modes, "resources", bp_array());
    bp_add(list, resource(1));
    bp_add(list, resource(2));
    list = bp_set(modes, "appStates", bp_array());
    bp_add(list, app_state(2, "state", 0, 1));
    bp_add(list, app_state(1, "speechMode", -1, 0));
    bp_add(list, app_state(3, "state", 0, 1));
    if (g_opt.audio) {
        list = bp_set(d, "audioLatencies", bp_array());
        latency(list, 100, 0);
        latency(list, 100, "default");
        latency(list, 100, "media");
        /* without telephony iOS offers no CarPlay audio at all */
        if (g_opt.telephony)
            latency(list, 100, "telephony");
        latency(list, 100, "speechRecognition");
        latency(list, 100, "alert");
        latency(list, 101, 0);
        latency(list, 101, "default");
        if (w)
            latency(list, 102, "default");
        list = bp_set(d, "audioFormats", bp_array());
        format(list, 100, "compatibility", assistant, mic);
        format(list, 101, "compatibility", navigation, 0);
        format(list, 100, "default", assistant, mic);
        format(list, 100, "alert", navigation, 0);
        format(list, 100, "media", F_MEDIA, 0);
        if (g_opt.telephony)
            format(list, 100, "telephony", w ? F_W_PHONE : F_PHONE, mic);
        format(list, 100, "speechRecognition", assistant, mic);
        format(list, 101, "default", navigation, 0);
        if (w)
            format(list, 102, "media", F_W_MEDIA_AAC, 0);
    }
    list = bp_set(d, "extendedFeatures", bp_array());
    bp_add(list, bp_str("vocoderInfo"));
    bp_add(list, bp_str("enhancedRequestCarUI"));
    /* the car-maker icon on CarPlay's home screen (2026-12-09).
     * Tapping it gives the screen back to us (modesChanged, see screen_owner); the image is ours
     * (scripts/make_carplay_icon.py), the label is the text under it */
    bp_set(d, "oemIconVisible", bp_bool(1));
    {
        /* the brand's picture first: carplay-icon.png (BMW), carplay-icon-mini.png or carplay-icon-rr.png in the package
         * folder (a square PNG, the car maker's logo); without it the built-in one */
        static unsigned char own[256 * 1024];
        const unsigned brand = car_brand();
        int n = file_read(BRANDS[brand].icon, own, sizeof(own));
        unsigned i;
        const int ours = n <= 24 && brand;   /* no file: the logo in the program */
        if (ours) {
            const unsigned char* const logo = brand == 1 ? ICON_MINI : ICON_RR;
            n = brand == 1 ? (int)sizeof(ICON_MINI) : (int)sizeof(ICON_RR);
            memcpy(own, logo, (unsigned)n);
        }
        bp_set(d, "oemIconLabel", bp_str(BRANDS[brand].label));
        if (brand)
            say("airplay: car brand %s", BRANDS[brand].label);
        list = bp_set(d, "oemIcons", bp_array());
        if (n > 24 && n < (int)sizeof(own) && !memcmp(own, "\x89PNG\r\n\x1a\n", 8) && !memcmp(own + 12, "IHDR", 4)) {
            struct bp* icon = bp_add(list, bp_dict());
            bp_set(icon, "widthPixels", bp_int(get32(own + 16)));   /* IHDR: big-endian, as get32 reads */
            bp_set(icon, "heightPixels", bp_int(get32(own + 20)));
            bp_set(icon, "prerendered", bp_bool(1));
            bp_set(icon, "imageData", bp_data(own, (unsigned)n));
            say("airplay: CarPlay icon from %s (%d bytes)", ours ? "the program" : BRANDS[brand].icon, n);
        } else {
            if (brand)
                say("airplay: no %s, the built-in icon instead", BRANDS[brand].icon);
            for (i = 0; i < sizeof(OEM_ICONS) / sizeof(OEM_ICONS[0]); ++i) {
                struct bp* icon = bp_add(list, bp_dict());
                bp_set(icon, "widthPixels", bp_int(OEM_ICONS[i].pixels));
                bp_set(icon, "heightPixels", bp_int(OEM_ICONS[i].pixels));
                bp_set(icon, "prerendered", bp_bool(1));
                bp_set(icon, "imageData", bp_data(OEM_ICONS[i].png, OEM_ICONS[i].size));
            }
        }
    }
    list = bp_set(d, "displays", bp_array());
    disp = bp_add(list, bp_dict());
    bp_set(disp, "uuid", bp_str(MAIN_UUID));
    bp_set(disp, "type", bp_int(110));
    bp_set(disp, "maxFPS", bp_int(g_opt.fps));
    bp_set(disp, "widthPixels", bp_int(g_opt.width));
    bp_set(disp, "heightPixels", bp_int(g_opt.height));
    bp_set(disp, "widthPixelsMax", bp_int(g_opt.width));
    bp_set(disp, "heightPixelsMax", bp_int(g_opt.height));
    bp_set(disp, "widthPhysical", bp_int(g_opt.width_mm));
    bp_set(disp, "heightPhysical", bp_int(g_opt.height_mm));
    /* features: knobs (0x02), no touch; primary input: the knob (3; 1 = touch screen, 2 = touch pad: a guess from
     * Apple's AirPlay constants, xcertplay only uses 1) */
    bp_set(disp, "features", bp_int(0x02));
    bp_set(disp, "primaryInputDevice", bp_int(3));
    /* the initial UI and map appearance: automatic (0), so the iPhone follows setNightMode (airplay_night_poll).
     * The keys are the ones ChairPlay (GPL-3.0) sends, written again */
    bp_set(disp, "uiAppearanceMode", bp_int(0));
    bp_set(disp, "uiAppearanceSetting", bp_int(0));
    bp_set(disp, "mapAppearanceMode", bp_int(0));
    bp_set(disp, "mapAppearanceSetting", bp_int(0));
    /* "MINI screen" (g_opt.mini, valinet/nbt-aacp 2c2a55c1, tried there in a MINI F56): the iPhone draws 1200 wide in the
     * middle, 40 px black on each side, so the round frame hides nothing. No safe area then and cornerMasks (the screen
     * masks its own corners), as there. */
    mini = g_opt.mini && g_opt.width == 1280 ? 40 : 0;
    list = bp_set(disp, "viewAreas", bp_array());
    area = bp_add(list, bp_dict());
    bp_set(area, "viewAreaIndex", bp_int(0));
    bp_set(area, "widthPixels", bp_int(g_opt.width - 2 * mini));
    bp_set(area, "heightPixels", bp_int(g_opt.height));
    bp_set(area, "originXPixels", bp_int(mini));
    bp_set(area, "originYPixels", bp_int(0));
    bp_set(area, "viewAreaTransitionControl", bp_int(0));
    bp_set(area, "viewAreaStatusBarEdge", bp_int(0));
    bp_set(area, "viewAreaSupportsFocusTransfer", bp_bool(0));
    if (mini) {
        bp_set(disp, "cornerMasks", bp_bool(1));
        say("airplay: MINI screen: the picture %d wide, %d px black on each side", g_opt.width - 2 * mini, mini);
    } else {
        safe = bp_set(area, "safeArea", bp_dict());
        bp_set(safe, "widthPixels", bp_int(g_opt.width));
        bp_set(safe, "heightPixels", bp_int(g_opt.height));
        bp_set(safe, "originXPixels", bp_int(0));
        bp_set(safe, "originYPixels", bp_int(0));
        bp_set(safe, "drawUIOutsideSafeArea", bp_bool(1));
    }
    bp_set(disp, "initialViewArea", bp_int(0));
    bp_set(disp, "adjacentViewAreas", bp_array());
    list = bp_set(d, "hidDevices", bp_array());
    bp_add(list, hid_device(HID_KNOB, "BMW iDrive Controller", KNOB_DESCRIPTOR, sizeof(KNOB_DESCRIPTOR)));
    bp_add(list, hid_device(HID_MEDIA, "BMW Media Keys", MEDIA_DESCRIPTOR, sizeof(MEDIA_DESCRIPTOR)));
    bp_add(list, hid_device(HID_PHONE, "BMW Telephony", PHONE_DESCRIPTOR, sizeof(PHONE_DESCRIPTOR)));
    return d;
}

/* ---- pairing ---- */

static void tlv_error(struct response* a, unsigned state)
{
    unsigned at = 0;
    a->body = (unsigned char*)malloc(6);
    if (!a->body) {
        a->status = 500;
        return;
    }
    tlv_byte(a->body, &at, T_STATE, state);
    tlv_byte(a->body, &at, T_ERROR, 2);
    a->body_n = at;
    a->type = "application/pairing+tlv8";
}

static void pair_setup(struct session* s, const struct request* q, struct response* a)
{
    unsigned char st[1], A[400], proof[64], data[1024], plain[1024], sub[512], out[1100];
    int k;
    unsigned at = 0;
    if (tlv_get(q->body, q->body_n, T_STATE, st, 1) != 1) {
        tlv_error(a, 0);
        return;
    }
    a->type = "application/pairing+tlv8";
    if (st[0] == 1) {   /* M1 -> M2: salt and B */
        const long long t0 = ms_now();
        const unsigned char* B;
        unsigned Bn = sizeof(s->srp.B);
        if (srp_next(&s->srp)) {
            tlv_error(a, 2);
            return;
        }
        s->srp_ready = 1;
        cp_step(STEP_SECURE, "CarPlay: securing the connection");
        say("airplay: pair-setup M1 -> M2 (SRP in %lld ms)", ms_now() - t0);
        tlv_byte(out, &at, T_STATE, 2);
        B = no_zeros(s->srp.B, &Bn);   /* as the iPhone sends its own */
        tlv_put(out, &at, T_KEY, B, Bn);
        tlv_put(out, &at, T_SALT, s->srp.salt, sizeof(s->srp.salt));
    } else if (st[0] == 3) {   /* M3 -> M4: the proofs */
        unsigned char M2[64];
        const int an = tlv_get(q->body, q->body_n, T_KEY, A, sizeof(A));
        const int pn = tlv_get(q->body, q->body_n, T_PROOF, proof, sizeof(proof));
        if (!s->srp_ready || an <= 0 || pn != 64 ||
            srp_verify(&s->srp, A, (unsigned)an, proof, (unsigned)pn, s->K, M2)) {
            say("airplay: pair-setup M3: wrong proof");
            tlv_error(a, 4);
            return;
        }
        s->have_K = 1;
        say("airplay: pair-setup M3 -> M4");
        tlv_byte(out, &at, T_STATE, 4);
        tlv_put(out, &at, T_PROOF, M2, 64);
    } else if (st[0] == 5) {   /* M5 -> M6: Ed25519 identities */
        unsigned char key[32], nonce[12], sign_key[32], ltpk[32], sig[64], msg[200];
        char id[64];
        int idn;
        unsigned m, sn = 0;
        k = tlv_get(q->body, q->body_n, T_DATA, data, sizeof(data));
        if (!s->have_K || k < 16) {
            tlv_error(a, 6);
            return;
        }
        s->have_K = 0;   /* one proof, one pairing */
        hkdf512(s->K, 64, "Pair-Setup-Encrypt-Salt", "Pair-Setup-Encrypt-Info", key, 32);
        nonce_label(nonce, "PS-Msg05");
        if (aead_open(key, nonce, 0, 0, data, (unsigned)k, plain)) {
            say("airplay: pair-setup M5 not authentic");
            tlv_error(a, 6);
            return;
        }
        m = (unsigned)k - 16;
        idn = tlv_get(plain, m, T_ID, (unsigned char*)id, sizeof(id) - 1);
        if (idn <= 0 || tlv_get(plain, m, T_KEY, ltpk, 32) != 32 || tlv_get(plain, m, T_SIG, sig, 64) != 64) {
            tlv_error(a, 6);
            return;
        }
        id[idn] = 0;
        hkdf512(s->K, 64, "Pair-Setup-Controller-Sign-Salt", "Pair-Setup-Controller-Sign-Info", sign_key, 32);
        memcpy(msg, sign_key, 32);
        memcpy(msg + 32, id, (unsigned)idn);
        memcpy(msg + 32 + idn, ltpk, 32);
        if (ed25519_verify(sig, ltpk, msg, 64 + (unsigned)idn)) {
            say("airplay: pair-setup M5: the iPhone's signature is wrong");
            tlv_error(a, 6);
            return;
        }
        pairing_save(id, ltpk);
        say("airplay: pair-setup M5: iPhone ..%s paired", log_end(id));
        hkdf512(s->K, 64, "Pair-Setup-Accessory-Sign-Salt", "Pair-Setup-Accessory-Sign-Info", sign_key, 32);
        memcpy(msg, sign_key, 32);
        memcpy(msg + 32, g_pairing_id, strlen(g_pairing_id));
        memcpy(msg + 32 + strlen(g_pairing_id), g_public, 32);
        ed25519_sign(sig, g_secret, msg, 64 + (unsigned)strlen(g_pairing_id));
        tlv_put(sub, &sn, T_ID, (const unsigned char*)g_pairing_id, (unsigned)strlen(g_pairing_id));
        tlv_put(sub, &sn, T_KEY, g_public, 32);
        tlv_put(sub, &sn, T_SIG, sig, 64);
        nonce_label(nonce, "PS-Msg06");
        aead_seal(key, nonce, 0, 0, sub, sn, data);
        tlv_byte(out, &at, T_STATE, 6);
        tlv_put(out, &at, T_DATA, data, sn + 16);
    } else {
        tlv_error(a, st[0] + 1u);
        return;
    }
    a->body = (unsigned char*)malloc(at);
    if (!a->body) {
        a->status = 500;
        return;
    }
    memcpy(a->body, out, at);
    a->body_n = at;
}

static void pair_verify(struct session* s, const struct request* q, struct response* a)
{
    unsigned char st[1], out[600], sub[200], data[300], nonce[12], sig[64], msg[200];
    unsigned at = 0, sn = 0;
    if (tlv_get(q->body, q->body_n, T_STATE, st, 1) != 1) {
        tlv_error(a, 0);
        return;
    }
    a->type = "application/pairing+tlv8";
    if (st[0] == 1) {   /* M1 -> M2 */
        const unsigned idn = (unsigned)strlen(g_pairing_id);
        if (tlv_get(q->body, q->body_n, T_KEY, s->peer_eph, 32) != 32) {
            tlv_error(a, 2);
            return;
        }
        x25519_keys(s->eph_secret, s->eph_public);
        x25519_shared(s->shared, s->eph_secret, s->peer_eph);
        s->have_shared = 0;
        hkdf512(s->shared, 32, "Pair-Verify-Encrypt-Salt", "Pair-Verify-Encrypt-Info", s->verify_key, 32);
        memcpy(msg, s->eph_public, 32);
        memcpy(msg + 32, g_pairing_id, idn);
        memcpy(msg + 32 + idn, s->peer_eph, 32);
        ed25519_sign(sig, g_secret, msg, 64 + idn);
        tlv_put(sub, &sn, T_ID, (const unsigned char*)g_pairing_id, idn);
        tlv_put(sub, &sn, T_SIG, sig, 64);
        nonce_label(nonce, "PV-Msg02");
        aead_seal(s->verify_key, nonce, 0, 0, sub, sn, data);
        tlv_byte(out, &at, T_STATE, 2);
        tlv_put(out, &at, T_KEY, s->eph_public, 32);
        tlv_put(out, &at, T_DATA, data, sn + 16);
        cp_step(STEP_SECURE, "CarPlay: securing the connection");
        say("airplay: pair-verify M1 -> M2");
    } else if (st[0] == 3) {   /* M3 -> M4: the iPhone proves it is the paired one; control keys */
        char id[64];
        int idn;
        unsigned char ltpk[32];
        const int k = tlv_get(q->body, q->body_n, T_DATA, data, sizeof(data));
        nonce_label(nonce, "PV-Msg03");
        /* data (300) holds more than sub (200), and mbedtls_chachapoly_auth_decrypt writes all k - 16 bytes before it
         * checks the tag: a longer T_DATA ran past sub on the stack, before pairing is checked. A real M3 is about
         * 120 bytes (T_ID, T_SIG, the tag). (valinet/nbt-aacp PR 20) */
        if (k < 16 || (unsigned)k - 16 > sizeof(sub) || aead_open(s->verify_key, nonce, 0, 0, data, (unsigned)k, sub)) {
            say("airplay: pair-verify M3 not authentic");
            tlv_error(a, 4);
            return;
        }
        idn = tlv_get(sub, (unsigned)k - 16, T_ID, (unsigned char*)id, sizeof(id) - 1);
        if (idn <= 0 || tlv_get(sub, (unsigned)k - 16, T_SIG, sig, 64) != 64) {
            tlv_error(a, 4);
            return;
        }
        id[idn] = 0;
        if (pairing_key(id, ltpk)) {
            say("airplay: pair-verify: iPhone ..%s is not paired with us (it pairs again)", log_end(id));
            tlv_error(a, 4);
            return;
        }
        memcpy(msg, s->peer_eph, 32);
        memcpy(msg + 32, id, (unsigned)idn);
        memcpy(msg + 32 + idn, s->eph_public, 32);
        if (ed25519_verify(sig, ltpk, msg, 64 + (unsigned)idn)) {
            say("airplay: pair-verify: the iPhone's signature is wrong");
            tlv_error(a, 4);
            return;
        }
        hkdf512(s->shared, 32, "Control-Salt", "Control-Write-Encryption-Key", s->c.key_read, 32);
        hkdf512(s->shared, 32, "Control-Salt", "Control-Read-Encryption-Key", s->c.key_write, 32);
        s->c.n_read = s->c.n_write = 0;
        s->have_shared = 1;
        s->encrypt_next = 1;   /* after this answer */
        tlv_byte(out, &at, T_STATE, 4);
        say("airplay: pair-verify done: iPhone ..%s, control connection encrypted from now on", log_end(id));
    } else {
        tlv_error(a, st[0] + 1u);
        return;
    }
    a->body = (unsigned char*)malloc(at);
    if (!a->body) {
        a->status = 500;
        return;
    }
    memcpy(a->body, out, at);
    a->body_n = at;
}

/* MFi authentication: {1, the iPhone's X25519 key} -> our key, the chip's certificate, its signature of
 * SHA-1(our key | the iPhone's key) encrypted with AES-128-CTR (key and IV from the X25519 secret) */
static void auth_setup(const struct request* q, struct response* a)
{
    unsigned char secret[32], pub[32], shared[32], h[20], key[20], iv[20], digest[32], sig[128], enc[128];
    const unsigned char* cert;
    unsigned certn, sl, dn, i, nz = 0;
    if (q->body_n != 33 || q->body[0] != 1 || acp_cert(&cert, &certn)) {
        say("airplay: auth-setup: %u bytes, or no chip", q->body_n);
        a->status = 400;
        return;
    }
    x25519_keys(secret, pub);
    x25519_shared(shared, secret, q->body + 1);
    for (i = 0; i < 32; ++i)
        nz |= shared[i];
    if (!nz) {
        a->status = 400;
        return;
    }
    sha1_of(key, (const unsigned char*)"AES-KEY", 7, shared, 32);
    sha1_of(iv, (const unsigned char*)"AES-IV", 6, shared, 32);
    if (acp_major() >= 3) {   /* 3.0 chips sign SHA-256 */
        sha256_of(digest, pub, 32, q->body + 1, 32);
        dn = 32;
    } else {
        sha1_of(h, pub, 32, q->body + 1, 32);
        memcpy(digest, h, 20);
        dn = 20;
    }
    if (acp_sign(digest, dn, sig, &sl)) {
        a->status = 500;
        return;
    }
    aes128_ctr(key, iv, sig, sl, enc);
    a->body = (unsigned char*)malloc(32 + 4 + certn + 4 + sl);
    if (!a->body) {
        a->status = 500;
        return;
    }
    memcpy(a->body, pub, 32);
    put32(a->body + 32, certn);
    memcpy(a->body + 36, cert, certn);
    put32(a->body + 36 + certn, sl);
    memcpy(a->body + 40 + certn, enc, sl);
    a->body_n = 40 + certn + sl;
    a->type = "application/octet-stream";
    say("airplay: auth-setup: chip certificate and signature sent");
}

/* ---- the event connection ---- */

/* A send to the iPhone is never done with g_m held: an iPhone that stops reading would stall every
 * thread that needs g_m (a new connection, the controller, the end of a session) until TCP gave up. A session's ev_tx keeps
 * its frames, nonces and CSeq in wire order; g_m only picks the session and pins it (ev_users), and the event thread waits
 * for the pins to go before it closes the socket. The send gives up after EVENT_SEND_MS; one that fails may have written
 * half a frame, so that connection is finished (ev_dead).
 * 20 s, not 3 (valinet/nbt-aacp bdd2a75, seen in a car there): a throttled iPhone stopped reading for 25 s and came out of
 * it when we waited, while 3 s cut the connection and the iPhone then ended the session. Only the sending thread waits;
 * the controller's turns are held back meanwhile (airplay_event_backlog, cp_input.c). */
#define EVENT_SEND_MS 20000

/* s's ev_tx held: one message (n bytes) sealed and sent on its event connection c */
static int ev_transmit(struct session* s, int c, const unsigned char* plain, unsigned n, int* err)
{
    unsigned wn;
    int r = -1;
    unsigned char* wire;
    *err = EPIPE;
    if (s->ev_broken)
        return -1;
    wire = seal_frames(&s->ev, plain, n, &wn);
    *err = ENOMEM;
    if (wire) {
        r = net_send(c, wire, (int)wn);
        *err = r ? errno : 0;
        free(wire);
    }
    s->ev_broken = r != 0;
    return r;
}

static void ev_done(struct session* s, int r, int err)   /* a send ended: unpin; a failed one ends the connection */
{
    int failed = 0;
    pthread_mutex_lock(&g_m);
    if (r && !s->ev_dead)
        failed = s->ev_dead = 1;
    if (--s->ev_users == 0)   /* unpinned, s may be freed */
        pthread_cond_broadcast(&g_ev_idle);
    pthread_mutex_unlock(&g_m);
    if (failed)
        say("airplay: event send failed (%s): the event connection is given up", strerror(err));
}

/* a command to the current session's iPhone over the event connection (any thread); takes command */
static int event_send(struct bp* command)
{
    char head[200];
    unsigned char *body, *plain;
    unsigned bn;
    int k, c, r = -1, err = ENOMEM;
    struct session* s;
    body = bp_encode(command, &bn);
    bp_free(command);
    if (!body)
        return -1;
    pthread_mutex_lock(&g_m);   /* the session is not freed while it is pinned (session_end joins its event thread) */
    s = g_cur;
    if (!s || s->ev_s < 0 || s->ev_dead) {
        pthread_mutex_unlock(&g_m);
        free(body);
        return -1;
    }
    c = s->ev_s;
    ++s->ev_users;
    ++s->ev_sent;
    pthread_mutex_unlock(&g_m);
    pthread_mutex_lock(&s->ev_tx);   /* the CSeq is taken with the frame: both stay in order */
    k = snprintf(head, sizeof(head), "POST /command RTSP/1.0\r\nContent-Type: " PLIST
                                     "\r\nContent-Length: %u\r\nCSeq: %u\r\n\r\n",
                 bn, ++s->ev_cseq);
    plain = (unsigned char*)malloc((unsigned)k + bn);
    if (plain) {
        memcpy(plain, head, (unsigned)k);
        memcpy(plain + k, body, bn);
        r = ev_transmit(s, c, plain, (unsigned)k + bn, &err);
        free(plain);
    }
    pthread_mutex_unlock(&s->ev_tx);
    ev_done(s, r, err);
    free(body);
    return r;
}

/* cp_iap2_air.c: iAP2 bytes for the iPhone */
int airplay_iap_send(const unsigned char* b, unsigned n)
{
    struct bp *c = bp_dict(), *p = bp_dict();
    bp_set(p, "data", bp_data(b, n));
    bp_set(c, "type", bp_str("iAPSendMessage"));
    bp_set(c, "params", p);
    return event_send(c);
}

static void handle_command(struct session* s, const struct bp* body);
static int is_current(const struct session* s);

/* nbt-aad is told that a session is there, and that none is there any more. A session that takes over is told as new; when it
 * ends before its event connection is there, the one before it is what nbt-aad still shows: so what was told counts here, not
 * how far the last one came. g_link_m: held over the sending, taken before every other lock. */
static pthread_mutex_t g_link_m = PTHREAD_MUTEX_INITIALIZER;
static int g_linked;

static void link_up(struct session* s)
{
    int ours;
    pthread_mutex_lock(&g_link_m);
    pthread_mutex_lock(&g_m);
    ours = g_cur == s;
    pthread_mutex_unlock(&g_m);
    if (ours) {
        g_linked = 1;
        audio_session(1);   /* before nbt-aad's record says "connected": the Bluetooth helper reads both */
        link_send(LINK_UP, 0, 0);
    }
    pthread_mutex_unlock(&g_link_m);
}

static void link_down(void)
{
    int none;
    pthread_mutex_lock(&g_link_m);
    pthread_mutex_lock(&g_m);
    none = !g_cur || g_cur->ev_s < 0;   /* else the next one is up already */
    pthread_mutex_unlock(&g_m);
    if (g_linked && none) {
        g_linked = 0;
        link_send(LINK_DOWN, 0, 0);
    }
    pthread_mutex_unlock(&g_link_m);
}

static void* event_thread(void* arg)
{
    struct session* s = (struct session*)arg;
    unsigned char* buf = s->ev_raw;
    unsigned char* plain = s->ev_plain;
    unsigned bn = 0, pn = 0;
    struct net_addr peer;
    int c = -1;
    while (!s->closing && !g_stop) {
        c = net_accept_from(s->ev_listen, &s->peer, &peer, 1000);
        if (c >= 0)
            break;
        if (c == -1)
            return 0;
    }
    if (c < 0)
        return 0;
    net_set_send_timeout(c, EVENT_SEND_MS);
    hkdf512(s->shared, 32, "Events-Salt", "Events-Write-Encryption-Key", s->ev.key_write, 32);
    hkdf512(s->shared, 32, "Events-Salt", "Events-Read-Encryption-Key", s->ev.key_read, 32);
    s->ev.n_read = s->ev.n_write = 0;
    pthread_mutex_lock(&g_m);
    s->ev_s = c;
    pthread_mutex_unlock(&g_m);
    say("airplay: event connection up");
    if (g_opt.link_port)
        link_up(s);
    while (!s->closing && !g_stop) {
        struct request q;
        int used, r;
        pthread_mutex_lock(&g_m);
        r = s->ev_dead;
        pthread_mutex_unlock(&g_m);
        if (r)
            break;
        r = net_recv(c, buf + bn, (int)(sizeof(s->ev_raw) - bn), 1000);
        if (r == -2)
            continue;
        if (r <= 0)
            break;
        cp_heard();
        bn += (unsigned)r;
        if (open_frames(&s->ev, buf, &bn, plain, &pn, sizeof(s->ev_plain))) {
            say("airplay: event connection: frame not authentic");
            break;
        }
        while ((used = parse_request(plain, pn, &q)) > 0) {
            if (!strncmp(q.method, "RTSP/", 5) || !strncmp(q.method, "HTTP/", 5)) {   /* the answer to one of ours */
                pthread_mutex_lock(&g_m);
                if (s->ev_answered != s->ev_sent)
                    ++s->ev_answered;
                pthread_mutex_unlock(&g_m);
            } else {
                struct response a;
                unsigned char* wire;
                unsigned wn;
                memset(&a, 0, sizeof(a));
                a.status = 200;
                if (!strcmp(q.method, "POST") && strstr(q.path, "/command")) {
                    struct bp* body = bp_decode(q.body, q.body_n);
                    if (is_current(s))   /* one taken over a moment ago must not move the new one's screen */
                        handle_command(s, body);
                    bp_free(body);
                }
                wire = build_response(&q, &a, &wn);
                if (wire) {
                    int err, sent;
                    pthread_mutex_lock(&g_m);
                    ++s->ev_users;
                    pthread_mutex_unlock(&g_m);
                    pthread_mutex_lock(&s->ev_tx);
                    sent = ev_transmit(s, c, wire, wn, &err);
                    pthread_mutex_unlock(&s->ev_tx);
                    ev_done(s, sent, err);
                    free(wire);
                }
            }
            memmove(plain, plain + used, pn - (unsigned)used);
            pn -= (unsigned)used;
        }
        if (used < 0) {
            say("airplay: event connection: unreadable message");
            break;
        }
    }
    say("airplay: event connection closed");
    pthread_mutex_lock(&g_m);
    s->ev_s = -1;   /* no new send starts; those in flight are waited for */
    while (s->ev_users)
        pthread_cond_wait(&g_ev_idle, &g_m);
    pthread_mutex_unlock(&g_m);
    net_close(c);
    return 0;
}

void airplay_hid(unsigned uid, const unsigned char* report, unsigned n)
{
    struct bp* c = bp_dict();
    char id[16];
    snprintf(id, sizeof(id), "%x", uid);
    bp_set(c, "type", bp_str("hidSendReport"));
    bp_set(c, "uuid", bp_str(id));
    bp_set(c, "hidReport", bp_data(report, n));
    event_send(c);
}

static void send_simple(const char* type, struct bp* params)
{
    struct bp* c = bp_dict();
    bp_set(c, "type", bp_str(type));
    bp_set(c, "params", params ? params : bp_dict());
    event_send(c);
}

/* nbt_knob: the car's own Bluetooth phone has a call (connection 090 / 093 in the car's sound table) */

/* the iPhone's last modesChanged: in a phone call (appState 2) */
static volatile int g_in_call;
static volatile int g_in_speech;  /* and Siri at work (appState 1, speechMode 1 or 2) */

int airplay_in_call(void)
{
    return g_in_call;
}

int airplay_in_speech(void)
{
    return g_in_speech;
}

void airplay_siri(void)
{
    struct bp* p = bp_dict();
    bp_set(p, "siriAction", bp_int(2));
    send_simple("requestSiri", p);
    p = bp_dict();
    bp_set(p, "siriAction", bp_int(3));
    send_simple("requestSiri", p);
}

void airplay_key_frame(void)
{
    send_simple("forceKeyFrame", 0);
}

/* MEDIA and TEL in CarPlay: the iPhone opens the app behind the URL, "nowplaying:" (whatever plays; car
 * 2026-12-11, JayJay3071/nbt-android-auto), "mobilephone:" (valinet/nbt-aacp, cp_tel.c) or "maps:" (cp_input.c) */
void airplay_request_ui(const char* url)
{
    struct bp* p = bp_dict();
    bp_set(p, "url", bp_str(url));
    send_simple("requestUI", p);
    say("airplay: the iPhone asked for %s", url);
}

static volatile long long g_ended_at;   /* see airplay_ended_at() */

long long airplay_ended_at(void)
{
    return g_ended_at;
}

/* our messages the iPhone has not answered yet (0: no event connection) */
int airplay_event_backlog(void)
{
    int r;
    pthread_mutex_lock(&g_m);
    r = g_cur && g_cur->ev_s >= 0 && !g_cur->ev_dead ? (int)(g_cur->ev_sent - g_cur->ev_answered) : 0;
    pthread_mutex_unlock(&g_m);
    return r;
}

int airplay_connected(void)
{
    int r;
    pthread_mutex_lock(&g_m);
    r = g_cur && g_cur->ev_s >= 0;
    pthread_mutex_unlock(&g_m);
    return r;
}

/* ---- timing: 32-byte packets, 210 request / 211 answer, timestamps at 8 (origin), 16 (receive), 24 (transmit) ---- */

static pthread_mutex_t g_clock = PTHREAD_MUTEX_INITIALIZER;
static long long g_offset_ns;   /* the iPhone's clock minus ours */
static int g_synced;
/* Our clock runs on CLOCK_MONOTONIC: the car sets its wall clock while driving (GPS), and a jump of it made the iPhone's
 * time wrong until the next measurements, with holes in the sound */
static long long g_wall_ns;     /* the wall clock minus CLOCK_MONOTONIC, taken once */
static int g_wall_taken;

static unsigned long long ntp_now(void)
{
    struct timespec t;
    long long ns;
    clock_gettime(CLOCK_MONOTONIC, &t);
    pthread_mutex_lock(&g_clock);
    if (!g_wall_taken) {
        struct timespec w;
        clock_gettime(CLOCK_REALTIME, &w);
        g_wall_ns = ((long long)w.tv_sec - t.tv_sec) * 1000000000LL + (w.tv_nsec - t.tv_nsec);
        g_wall_taken = 1;
    }
    ns = (long long)t.tv_sec * 1000000000LL + t.tv_nsec + g_wall_ns + g_offset_ns;
    pthread_mutex_unlock(&g_clock);
    {
        const unsigned long long sec = (unsigned long long)(ns / 1000000000LL) + 2208988800ULL;
        const unsigned long long frac = ((unsigned long long)(ns % 1000000000LL) << 32) / 1000000000ULL;
        return sec << 32 | frac;
    }
}

static void put_ntp(unsigned char* p, unsigned long long v)
{
    put32(p, (unsigned)(v >> 32));
    put32(p + 4, (unsigned)v);
}

static unsigned long long get_ntp(const unsigned char* p)
{
    return (unsigned long long)get32(p) << 32 | get32(p + 4);
}

static double ntp_seconds(long long d)
{
    return (double)d / 4294967296.0;
}

static unsigned long long g_pending_t1;
static double g_best_rtt = 1e9, g_best_offset;
static int g_picks;

static void timing_answer(const unsigned char* m)
{
    const unsigned long long t4 = ntp_now(), t1 = get_ntp(m + 8), t2 = get_ntp(m + 16), t3 = get_ntp(m + 24);
    double offset, rtt;
    if (!t1 || t1 != g_pending_t1)   /* 0: nothing is asked just now */
        return;
    g_pending_t1 = 0;
    offset = (ntp_seconds((long long)(t2 - t1)) + ntp_seconds((long long)(t3 - t4))) / 2;
    rtt = ntp_seconds((long long)(t4 - t1)) - ntp_seconds((long long)(t3 - t2));
    if (rtt < 0)
        return;
    if (rtt < g_best_rtt) {
        g_best_rtt = rtt;
        g_best_offset = offset;
    }
    if (++g_picks < 2)
        return;
    g_picks = 0;
    pthread_mutex_lock(&g_clock);
    if (!g_synced || g_best_offset > 0.128 || g_best_offset < -0.128) {
        g_offset_ns += (long long)(g_best_offset * 1e9);
        if (!g_synced)
            say("airplay: clock synchronised (offset %.3f s, round trip %.1f ms)", g_best_offset, g_best_rtt * 1000);
        g_synced = 1;
    } else
        g_offset_ns += (long long)(g_best_offset * 1e9 / 8);
    pthread_mutex_unlock(&g_clock);
    g_best_rtt = 1e9;
}

static void* timing_rx(void* arg)
{
    struct session* s = (struct session*)arg;
    unsigned char m[128], a[32];
    struct net_addr from;
    while (!s->closing && !g_stop) {
        const int n = net_recvfrom(s->ntp_s, m, sizeof(m), 1000, &from);
        if (n == -2)
            continue;
        if (n < 0)
            break;
        if (n < 32 || !net_same_ip(&from, &s->peer))   /* others in the network do not set our clock */
            continue;
        cp_heard();
        if (m[1] == 210) {   /* a request: answered */
            memset(a, 0, sizeof(a));
            a[0] = 0x80;
            a[1] = 211;
            put16(a + 2, 7);
            memcpy(a + 8, m + 24, 8);
            put_ntp(a + 16, ntp_now());
            put_ntp(a + 24, ntp_now());
            net_sendto(s->ntp_s, a, 32, &from);
        } else if (m[1] == 211) {
            s->clock_seen = 1;
            timing_answer(m);
        }
    }
    return 0;
}

static void* timing_tx(void* arg)
{
    struct session* s = (struct session*)arg;
    unsigned char m[32];
    struct net_addr to = s->peer;
    to.port = s->ntp_peer_port;
    while (!s->closing && !g_stop) {
        memset(m, 0, sizeof(m));
        m[0] = 0x80;
        m[1] = 210;
        put16(m + 2, 7);
        g_pending_t1 = ntp_now();
        put_ntp(m + 24, g_pending_t1);
        net_sendto(s->ntp_s, m, 32, &to);
        sleep_ms(1000);
    }
    return 0;
}

/* ---- SETUP ---- */

static void stream_key(const struct session* s, unsigned long long connection, const char* label, unsigned char key[32])
{
    char salt[64];
    snprintf(salt, sizeof(salt), "DataStream-Salt%llu", connection);
    hkdf512(s->shared, 32, salt, label, key, 32);
}

static pthread_mutex_t g_home_m = PTHREAD_MUTEX_INITIALIZER;
static int g_screen_owner;        /* entity of resource 1 in the last modesChanged (0 = none yet) */
static int g_had_screen;          /* the iPhone had the screen in this session */
static int g_given_back;          /* it gave it back: waiting for the page to be left and opened again */
static int g_left;                /* since then, the page was left (picture hidden) */

/* Held while the picture, the sound or the microphone of THE session is opened or closed: an iPhone that is back at once found
 * the end of its old session still at it, and lost its sound or its event connection to that. Taken before every other lock. */
static pthread_mutex_t g_use = PTHREAD_MUTEX_INITIALIZER;

static int is_current(const struct session* s)
{
    int r;
    pthread_mutex_lock(&g_m);
    r = g_cur == s && !s->drop;
    pthread_mutex_unlock(&g_m);
    return r;
}

/* A connection is THE session from its SETUP on, not from connecting: the iPhone may open others next to it (and on
 * iDrive 4 anything in the hotspot can), and those must neither take the keys away nor close the picture.
 * -1: this connection has been told to end already. It would end the session in use and then itself. */
static int session_claim(struct session* s)
{
    struct session* before;
    pthread_mutex_lock(&g_use);   /* the end of the one before may still be closing its things (session_end) */
    pthread_mutex_lock(&g_m);
    if (s->drop) {
        pthread_mutex_unlock(&g_m);
        pthread_mutex_unlock(&g_use);
        return -1;
    }
    before = g_cur;
    g_cur = s;
    g_ended_at = 0;   /* the one before may have ended after this one connected */
    if (before != s)
        s->claimed = ms_now();
    if (before && before != s) {
        net_listen_stop(before->ev_listen);   /* or it takes our event connection. Here it is not closed yet: session_end takes g_cur away first */
        before->drop = 1;   /* nothing of it is used any more: its connection is closed too, not only its picture (issue 42) */
    }
    pthread_mutex_unlock(&g_m);
    if (before == s) {
        pthread_mutex_unlock(&g_use);
        return 0;
    }
    input_session();
    g_in_call = g_in_speech = 0;   /* the one before may have ended in a call or with Siri at work */
    flag_clear(CP_RAM "voice");
    if (before) {   /* its own end no longer touches these (session_end) */
        say("airplay: a new session takes over");
        mic_stop();
        screen_close();
        audio_stream_close(-1);
        air_close();
    }
    pthread_mutex_unlock(&g_use);
    pthread_mutex_lock(&g_home_m);   /* a new session starts with the screen at the car: not the BMW icon */
    g_screen_owner = g_had_screen = g_given_back = g_left = 0;
    pthread_mutex_unlock(&g_home_m);
    return 0;
}

static void setup_session(struct session* s, const struct bp* d, struct response* a)
{
    struct bp *answer, *features;
    const struct bp* asked = bp_get(d, "features");
    unsigned short ev_port = 0, ntp_port = 0;
    unsigned i;
    const char* name = bp_text(d, "name");
    const char* model = bp_text(d, "model");
    if (session_claim(s)) {
        say("airplay: SETUP on a connection that is about to be closed: refused");
        a->status = 403;
        return;
    }
    answer = bp_dict();
    if (name || model)
        say("airplay: iPhone \"%s\" (%s, ..%s)", !name ? "?" : log_verbose() ? name : "***", model ? model : "?",
            log_end(bp_text(d, "deviceID") ? bp_text(d, "deviceID") : "?"));
    s->ntp_peer_port = (unsigned short)bp_num_or(d, "timingPort", 0);
    if (s->ev_listen < 0) {
        const int l = net_tcp_listen(0, &ev_port);
        net_listen_only(l, &s->peer);
        pthread_mutex_lock(&g_m);
        s->ev_listen = l;
        if (g_cur != s)   /* the next one has taken over already */
            net_listen_stop(l);
        pthread_mutex_unlock(&g_m);
        if (s->ev_listen >= 0 && !pthread_create(&s->ev_thread, 0, event_thread, s))
            s->ev_thread_on = 1;
    }
    if (s->ntp_s < 0) {
        s->ntp_s = net_udp(0, &ntp_port);
        if (s->ntp_s >= 0 && !pthread_create(&s->ntp_rx, 0, timing_rx, s)) {
            s->ntp_on = 1;   /* answers the iPhone's requests */
            if (s->ntp_peer_port && !pthread_create(&s->ntp_tx, 0, timing_tx, s))
                s->ntp_on = 2;   /* and asks it every second */
        }
    }
    bp_set(answer, "timingPort", bp_int(ntp_port));
    bp_set(answer, "eventPort", bp_int(ev_port));
    if (bp_num_or(d, "keepAliveLowPower", 0) && s->keepalive_s < 0) {
        unsigned short kp = 0;
        s->keepalive_s = net_udp(0, &kp);   /* never read: what comes is dropped once its queue is full */
        bp_set(answer, "keepAlivePort", bp_int(kp));
    }
    features = bp_set(answer, "enabledFeatures", bp_array());
    if (asked && asked->type == BP_ARRAY)
        for (i = 0; i < asked->n; ++i) {
            if (asked->items[i]->type == BP_STR && !strcmp(asked->items[i]->s, "viewAreas"))
                bp_add(features, bp_str("viewAreas"));
            else if (asked->items[i]->type == BP_STR && !strcmp(asked->items[i]->s, "iAPChannel") && air_wanted()) {
                bp_add(features, bp_str("iAPChannel"));
                s->iap_air = 1;
            }
        }
    log_plist("SETUP answer", answer);
    plist_answer(a, answer);
}

#define IAP_CLIENT "E9459FD0"   /* how the clientTypeUUID of a stream with iAP2 begins; type 130 is used for other things too */
enum { STREAMS_MAX = 8 };   /* in one SETUP; the iPhone asks for one or two */
static void setup_streams(struct session* s, const struct bp* list, struct response* a)   /* g_use is held */
{
    struct bp *answer = bp_dict(), *streams = bp_set(answer, "streams", bp_array());
    unsigned i;
    if (list->n > STREAMS_MAX)
        say("airplay: SETUP with %u streams: only the first %d count", list->n, STREAMS_MAX);
    for (i = 0; i < list->n && i < STREAMS_MAX && is_current(s); ++i) {
        const struct bp* st = list->items[i];
        const long long type = bp_num_or(st, "type", -1);
        const struct bp* idv = bp_get(st, "streamConnectionID");
        const unsigned long long connection = idv && idv->type == BP_INT ? idv->u : 0;
        unsigned char key[32];
        stream_key(s, connection, "DataStream-Output-Encryption-Key", key);
        if (type == 110) {
            unsigned short port = 0;
            if (screen_open(key, &s->peer, &port))
                continue;
            s->screen = 1;
            cp_step(STEP_PICTURE, "CarPlay: waiting for the picture");
            {
                struct bp* e = bp_add(streams, bp_dict());
                bp_set(e, "type", bp_int(110));
                bp_set(e, "dataPort", bp_int(port));
            }
            say("airplay: screen stream on port %u", port);
        } else if (type >= 100 && type <= 102) {
            unsigned short dp = 0, cport = 0;
            const char* audio_type = bp_text(st, "audioType");
            const unsigned long long fmt = (unsigned long long)bp_num_or(st, "audioFormat", 0);
            if (!g_opt.audio ||
                audio_stream_open((int)type, audio_type ? audio_type : "default", fmt, connection, key, &dp, &cport))
                continue;
            audio_stream_control((int)type, (unsigned short)bp_num_or(st, "controlPort", 0));
            s->audio[type - 100] = 1;
            {
                struct bp* e = bp_add(streams, bp_dict());
                bp_set(e, "type", bp_int(type));
                bp_set(e, "dataPort", bp_int(dp));
                bp_set(e, "controlPort", bp_int(cport));
                bp_set(e, "streamConnectionID", bp_uint(connection));
            }
            /* the microphone: the iPhone gives its port in the main audio stream's SETUP */
            if (type == 100 && g_opt.mic && bp_num_or(st, "dataPort", 0) > 0) {
                int ch = 1, codec = 0, rate = 0;
                s->mic_to = s->peer;
                s->mic_to.port = (unsigned short)bp_num_or(st, "dataPort", 0);
                stream_key(s, connection, "DataStream-Input-Encryption-Key", s->mic_key);
                audio_format(fmt, &codec, &rate, &ch);
                s->mic_codec = codec;
                s->mic_rate = rate;
                s->mic_channels = ch;
                s->mic_call = audio_type && !strcmp(audio_type, "telephony");
                s->mic_frames = (int)bp_num_or(st, "framesPerPacket", 0);
                s->mic_pending = 1;
            }
        } else if (type == 130 && s->iap_air && bp_text(st, "clientTypeUUID") && !strncasecmp(bp_text(st, "clientTypeUUID"), IAP_CLIENT, 8)) {
            unsigned char to[32];
            unsigned short port = 0;
            idv = bp_get(st, "seed");   /* here the keys come from that */
            stream_key(s, idv && idv->type == BP_INT ? idv->u : 0, "DataStream-Output-Encryption-Key", key);
            stream_key(s, idv && idv->type == BP_INT ? idv->u : 0, "DataStream-Input-Encryption-Key", to);
            if (air_open(key, to, &s->peer, &port))
                continue;
            {
                struct bp* e = bp_add(streams, bp_dict());
                bp_set(e, "type", bp_int(130));
                bp_set(e, "streamID", bp_int(1));
                bp_set(e, "dataPort", bp_int(port));
            }
            say("airplay: song, calls and directions come over the Wi-Fi from now on, port %u", port);
        } else
            say("airplay: stream type %lld not offered", type);
    }
    log_plist("SETUP streams answer", answer);
    plist_answer(a, answer);
    if (s->screen)
        cp_reached(STOP_AIRPLAY);
}

static void teardown(struct session* s, const struct bp* d)
{
    const struct bp* list = bp_get(d, "streams");
    unsigned i;
    if (!list || list->type != BP_ARRAY || !list->n) {
        say("airplay: TEARDOWN of everything");
        screen_close();
        audio_stream_close(-1);
        mic_stop();
        air_close();
        s->screen = 0;
        memset(s->audio, 0, sizeof(s->audio));
        return;
    }
    for (i = 0; i < list->n; ++i) {
        const long long type = bp_num_or(list->items[i], "type", -1);
        say("airplay: TEARDOWN of stream %lld", type);
        if (type == 110) {
            screen_close();
            s->screen = 0;
        } else if (type >= 100 && type <= 102) {
            if (type == 100)
                mic_stop();
            audio_stream_close((int)type);
            s->audio[type - 100] = 0;
        } else if (type == 130)
            air_close();
    }
}

/* ---- the screen given back to the car (the BMW icon) ----
 * modesChanged lists who owns each resource: resourceID 1 the screen, entity 1 the iPhone, 2 the car (car 2026-12-09:
 * the session starts with the screen at 2, the iPhone takes it at once). When the iPhone gives the screen back after it
 * had it (the BMW icon on CarPlay's home screen), nbt-aad gives it to iDrive (LINK_EXIT). Once the driver has opened CarPlay
 * again, the screen is asked back (requestUI). */
static long long g_given_back_at, g_asked_back_at;

static void exit_to_idrive(const char* why)
{
    say("home: %s: iDrive gets the screen", why);
    link_send(LINK_EXIT, 0, 0);
}

static void screen_owner(int owner)
{
    pthread_mutex_lock(&g_home_m);
    const int before = g_screen_owner;
    g_screen_owner = owner;
    if (owner == 1) {
        g_had_screen = 1;
        g_given_back = 0;
    } else if (owner == 2 && before == 1 && g_had_screen) {
        g_given_back = 1;
        g_left = 0;
        g_given_back_at = ms_now();
        g_asked_back_at = 0;
        exit_to_idrive("the iPhone gave the screen back");
    }
    pthread_mutex_unlock(&g_home_m);
}

/* the watch thread, every 200 ms: the screen asked back once CarPlay is opened again after the BMW icon */
void airplay_home_poll(void)
{
    int ask = 0;
    const long long now = ms_now();
    const int hidden = link_hidden();
    pthread_mutex_lock(&g_home_m);
    if (g_given_back && g_screen_owner == 2) {
        if (hidden)
            g_left = 1;
        else if ((g_left || now - g_given_back_at >= 6000) && now - g_asked_back_at >= 3000) {
            /* opened again; or the page never went (the plugin ignored the request): not a still picture forever */
            ask = 1;
            g_asked_back_at = now;
            say("home: %s, asking the iPhone for the screen (requestUI)",
                g_left ? "CarPlay opened again" : "the page stayed for 6 s");
        }
    }
    pthread_mutex_unlock(&g_home_m);
    if (ask)
        send_simple("requestUI", 0);
}

/* Night mode: the iPhone is told with the command setNightMode {params: {nightMode: bool}} on the event
 * connection, once it is up and whenever the value changes, as ChairPlay (GPL-3.0, upstream AirPlaySession setNightMode)
 * does. The menu app works out what it is to be (Settings, "Day / night"; nbt_aad4_app.cpp nightTick) and writes it for both
 * phones: "daynight <n>", 2 night, 1 day, 0 the iPhone's own. Not seen in a car yet. */
#ifndef NIGHT_FILE
#define NIGHT_FILE "/dev/shmem/nbt-aad-daynight"
#endif
void airplay_night_poll(void)
{
    static long long next;
    static unsigned told_c;
    static int told = -1;
    struct bp *c, *p;
    unsigned conn = 0;
    char b[32];
    int n;
    if (ms_now() < next)
        return;
    next = ms_now() + 1000;
    pthread_mutex_lock(&g_m);
    if (g_cur && g_cur->ev_s >= 0 && !g_cur->ev_dead)
        conn = g_cur->number;
    pthread_mutex_unlock(&g_m);
    if (conn != told_c)
        told = -1;   /* a new session is told again */
    told_c = conn;
    if (!conn || (n = file_read(NIGHT_FILE, b, sizeof(b) - 1)) <= 0)
        return;
    b[n] = 0;
    if (sscanf(b, "daynight %d", &n) != 1 || (n != 1 && n != 2) || n == told)
        return;
    c = bp_dict();
    bp_set(c, "type", bp_str("setNightMode"));
    p = bp_set(c, "params", bp_dict());
    bp_set(p, "nightMode", bp_bool(n == 2));
    if (event_send(c))
        return;
    told = n;
    say("airplay: the iPhone was told it is %s", n == 2 ? "night" : "day");
}

/* modesChanged: who owns the screen and the sound; the speech state (Siri) for nbt_knob (nbt-aa-voice) */
static void handle_command(struct session* s, const struct bp* body)
{
    const char* type = bp_text(body, "type");
    const struct bp* params = bp_get(body, "params");
    (void)s;
    if (!type)
        return;
    log_plist("command", body);
    if (!strcmp(type, "modesChanged") && params) {
        const struct bp* states = bp_get(params, "appStates");
        const struct bp* resources = bp_get(params, "resources");
        unsigned i;
        if (resources && resources->type == BP_ARRAY)
            for (i = 0; i < resources->n; ++i)
                if (bp_num_or(resources->items[i], "resourceID", -1) == 1)
                    screen_owner((int)bp_num_or(resources->items[i], "entity", 0));
                else if (bp_num_or(resources->items[i], "resourceID", -1) == 2 &&
                         bp_num_or(resources->items[i], "entity", -1) == 1)
                    audio_main_audio_active();
        int in_call = 0;
        if (states && states->type == BP_ARRAY)
            for (i = 0; i < states->n; ++i)
                if (bp_num_or(states->items[i], "appStateID", -1) == 2)
                    in_call = bp_num_or(states->items[i], "entity", 0) == 1;
                else if (bp_num_or(states->items[i], "appStateID", -1) == 1) {
                    const long long mode = bp_num_or(states->items[i], "speechMode", -1);
                    g_in_speech = mode == 1 || mode == 2;
                    if (g_in_speech)
                        flag_set(CP_RAM "voice", 0);
                    else
                        flag_clear(CP_RAM "voice");
                }
        g_in_call = in_call;
    } else if (!strcmp(type, "requestUI")) {
        /* the BMW icon on CarPlay's home screen (car 2026-12-09: a tap sent requestUI with empty params; the iPhone
         * kept the screen, modesChanged did not change). It keeps streaming, so opening CarPlay again shows it at once */
        exit_to_idrive("BMW icon tapped (requestUI)");
    } else if (!strcmp(type, "requestViewArea") && params) {
        struct bp* p = bp_dict();
        bp_set(p, "uuid", bp_str(MAIN_UUID));
        bp_set(p, "viewAreaIndex", bp_int(0));
        bp_set(p, "adjacentViewAreas", bp_array());
        bp_set(p, "animationDurationMillis", bp_int(0));
        send_simple("updateViewArea", p);
    }
}

/* ---- requests on the control connection ---- */

static void handle(struct session* s, const struct request* q, struct response* a)
{
    a->status = 200;
    if (!strcmp(q->method, "SETUP")) {
        struct bp* d;
        const struct bp* streams;
        if (!s->have_shared) {   /* it opens ports, starts threads and takes over: only for a paired iPhone (issue 42) */
            say("airplay: SETUP before pair-verify: refused");
            a->status = 403;
            return;
        }
        d = bp_decode(q->body, q->body_n);
        streams = bp_get(d, "streams");
        if (!d) {
            a->status = 400;
            return;
        }
        log_plist("SETUP", d);
        if (streams && streams->type == BP_ARRAY) {
            /* The microphone, the sound and the picture belong to THE session: asked for by another connection, they came on
             * without a word on the screen, and stayed on when it had gone. */
            pthread_mutex_lock(&g_use);
            if (is_current(s))
                setup_streams(s, streams, a);
            else {
                say("airplay: SETUP of streams without a session: refused");
                a->status = 403;
            }
            pthread_mutex_unlock(&g_use);
        } else
            setup_session(s, d, a);
        bp_free(d);
        return;
    }
    if (!strcmp(q->method, "RECORD")) {
        say("airplay: RECORD");
        return;
    }
    if (!strcmp(q->method, "TEARDOWN")) {
        struct bp* d = bp_decode(q->body, q->body_n);
        pthread_mutex_lock(&g_use);
        if (is_current(s))   /* another connection's streams are not its to close */
            teardown(s, d);
        pthread_mutex_unlock(&g_use);
        bp_free(d);
        return;
    }
    if (strstr(q->path, "/pair-setup")) {
        pair_setup(s, q, a);
        return;
    }
    if (strstr(q->path, "/pair-verify")) {
        pair_verify(s, q, a);
        return;
    }
    if (strstr(q->path, "/auth-setup")) {
        if (!s->have_shared) {   /* the car's chip signs for nobody else; an iPhone asks after pair-verify */
            say("airplay: auth-setup before pair-verify: refused");
            a->status = 403;
            return;
        }
        auth_setup(q, a);
        return;
    }
    if (strstr(q->path, "/info")) {
        struct bp* info = info_plist();
        say("airplay: /info (%ux%u, %u fps)", g_opt.width, g_opt.height, g_opt.fps);
        plist_answer(a, info);
        return;
    }
    if (!strcmp(q->method, "POST") && strstr(q->path, "/command")) {
        struct bp* d = bp_decode(q->body, q->body_n);
        if (g_cur == s)
            handle_command(s, d);
        bp_free(d);
        return;
    }
    if (!strcmp(q->method, "POST") && strstr(q->path, "/feedback")) {
        struct bp *d = bp_dict(), *streams = bp_set(d, "streams", bp_array());
        audio_feedback(streams, ntp_now());
        if (streams->n)
            plist_answer(a, d);
        else
            bp_free(d);
        return;
    }
    say("airplay: %s %s (%u bytes): answered 200", q->method, q->path, q->body_n);
}

static int send_answer(struct session* s, const struct request* q, struct response* a)
{
    unsigned n, wn;
    unsigned char* wire = build_response(q, a, &n);
    int r = -1;
    free(a->body);
    if (!wire)
        return -1;
    if (s->encrypted) {
        unsigned char* sealed = seal_frames(&s->c, wire, n, &wn);
        if (sealed) {
            r = net_send(s->s, sealed, (int)wn);
            free(sealed);
        }
    } else
        r = net_send(s->s, wire, (int)n);
    free(wire);
    if (s->encrypt_next) {
        s->encrypt_next = 0;
        s->encrypted = 1;
    }
    return r;
}

static void session_end(struct session* s)
{
    int current = 0;
    s->closing = 1;
    pthread_mutex_lock(&g_use);   /* the next session waits until all this is closed (session_claim) */
    pthread_mutex_lock(&g_m);
    net_listen_stop(s->ev_listen);
    if (g_cur == s) {
        g_cur = 0;
        current = 1;
    }
    if (!g_cur)          /* now: what follows takes seconds, and the next try may write its own steps by then */
        cp_step_over();
    pthread_mutex_unlock(&g_m);
    if (current && g_opt.link_port)
        link_down();
    if (current) {
        mic_stop();
        screen_close();
        audio_stream_close(-1);
        air_close();
        audio_session(0);
        g_in_speech = 0;
        flag_clear(CP_RAM "voice");
    }
    pthread_mutex_unlock(&g_use);
    if (s->ev_thread_on)
        pthread_join(s->ev_thread, 0);
    net_close(s->ev_listen);
    if (s->ntp_on) {
        pthread_join(s->ntp_rx, 0);
        if (s->ntp_on == 2)
            pthread_join(s->ntp_tx, 0);
    }
    net_close(s->ntp_s);
    net_close(s->keepalive_s);
    net_close(s->s);
    pthread_mutex_lock(&g_use);
    pthread_mutex_lock(&g_m);
    current = current && !g_cur;
    pthread_mutex_unlock(&g_m);
    if (current)   /* the event thread may have set it once more; not when the next session is there */
        flag_clear(CP_RAM "voice");
    pthread_mutex_unlock(&g_use);
}

/* Room for one more connection? Each has a thread and 0.5 MB. A phone that left the hotspot leaves its connection open
 * here, so with SESSIONS_KEEP of them the oldest that is not THE session is told to end; SESSIONS_MAX are never passed. */
#define SESSIONS_KEEP 5
#define SESSIONS_MAX 8
static int session_enter(struct session* s)
{
    struct session *i, *oldest = 0;
    unsigned n = 0, staying = 0, end = 0;
    pthread_mutex_lock(&g_m);
    for (i = g_newest; i; i = i->older) {
        ++n;
        staying += !i->drop;
        if (i != g_cur && !i->drop)
            oldest = i;
    }
    if (n < SESSIONS_MAX && staying >= SESSIONS_KEEP && oldest) {
        oldest->drop = 1;
        end = oldest->number;
    }
    if (n < SESSIONS_MAX) {
        s->older = g_newest;
        g_newest = s;
    }
    pthread_mutex_unlock(&g_m);
    if (end)
        say("airplay: %u connections open: the oldest one not in use (%u) is closed", n, end);
    if (n >= SESSIONS_MAX)
        say("airplay: too many connections: this one is refused");
    return n < SESSIONS_MAX ? 0 : -1;
}

static void session_leave(struct session* s)
{
    struct session** i;
    pthread_mutex_lock(&g_m);
    for (i = &g_newest; *i; i = &(*i)->older)
        if (*i == s) {
            *i = s->older;
            break;
        }
    pthread_mutex_unlock(&g_m);
}

/* An iPhone whose Wi-Fi was switched off, or that was carried away, closes nothing: its last picture stayed on the screen for
 * good (MINI F54, 2026-12-30). One that is there answers our clock request every second. So a session in use whose iPhone has
 * done that and then sends nothing at all any more, no picture and no sound either, for NBT_CP_GONE_S seconds (10; 0 = off)
 * is over. Seen in several looks a second apart: after a stall of our own its packets are still waiting to be read. */
enum { START_MS = 20000 };
static int iphone_gone(struct session* s, int* looks)
{
    static int limit = -1;
    int current, started;
    if (limit < 0) {
        const char* e = getenv("NBT_CP_GONE_S");
        limit = e && *e ? atoi(e) : 10;
        if (limit < 0 || limit > 600)
            limit = 10;
    }
    pthread_mutex_lock(&g_m);
    current = g_cur == s;
    /* one that left before it answered at all, in the middle of the start, would stay for good */
    started = s->clock_seen || (s->ev_s < 0 && ms_now() - s->claimed > START_MS);
    pthread_mutex_unlock(&g_m);
    if (!limit || !g_opt.wireless || !current || !started || cp_silent_ms() < (unsigned)limit * 1000u) {
        *looks = 0;
        return 0;
    }
    if (++*looks < 3)
        return 0;
    say("airplay: nothing from the iPhone for %u s: it has left the Wi-Fi, the session ends", cp_silent_ms() / 1000);
    ram_write(CP_RAM "relink", "1\n", 2);   /* id4_bt.cpp: a Bluetooth link that is still there starts anew */
    return 1;
}

/* A connection that has not proved within NBT_CP_PAIR_S seconds (60; 0 = off) that it is an iPhone paired with us is closed,
 * also one that sends something now and then (issue 42). An iPhone is through with it in a few seconds. */
static int never_paired(const struct session* s)
{
    static int limit = -1;
    if (limit < 0) {
        const char* e = getenv("NBT_CP_PAIR_S");
        limit = e && *e ? atoi(e) : 60;
        if (limit < 0 || limit > 600)
            limit = 60;
    }
    if (!limit || s->have_shared || ms_now() - s->since < limit * 1000ll)
        return 0;
    say("airplay: connection %u has not paired in %d s: closed", s->number, limit);
    return 1;
}

static void* session_thread(void* arg)
{
    struct session* s = (struct session*)arg;
    unsigned char* raw = s->raw;
    unsigned char* plain = s->plain;
    unsigned rn = 0, pn = 0;
    int looks = 0, stuck = 0;
    char peer[80];
    say("airplay: connection from %s", net_text(&s->peer, peer, sizeof(peer)));
    g_ended_at = 0;
    net_set_send_timeout(s->s, EVENT_SEND_MS);   /* one that reads nothing does not keep its place either */
    while (!g_stop && !s->drop && !stuck) {
        struct request q;
        int used;
        const int r = net_recv(s->s, s->encrypted ? raw + rn : plain + pn,
                               (int)(s->encrypted ? sizeof(s->raw) - rn : sizeof(s->plain) - pn), 1000);
        if (never_paired(s))
            break;
        if (r == -2) {
            if (iphone_gone(s, &looks))
                break;
            continue;
        }
        if (r <= 0) {
            say("airplay: the iPhone closed the connection");
            break;
        }
        if (s->encrypted)   /* another device in the network cannot keep it up */
            cp_heard();
        if (s->encrypted) {
            rn += (unsigned)r;
            if (open_frames(&s->c, raw, &rn, plain, &pn, sizeof(s->plain))) {
                say("airplay: control frame not authentic");
                break;
            }
        } else
            pn += (unsigned)r;
        while ((used = parse_request(plain, pn, &q)) > 0) {
            struct response a;
            memset(&a, 0, sizeof(a));
            if (!strstr(q.path, "/feedback"))
                say("airplay: <- %s %s (%u bytes)", q.method, q.path, q.body_n);
            handle(s, &q, &a);
            if (send_answer(s, &q, &a)) {   /* part of it may be out: nothing can follow */
                say("airplay: the answer could not be sent: the connection ends");
                stuck = 1;
                break;
            }
            if (s->mic_pending) {   /* after the SETUP answer, as xcertplay */
                s->mic_pending = 0;
                pthread_mutex_lock(&g_use);
                if (is_current(s))
                    mic_start(&s->mic_to, s->mic_key, s->mic_codec, s->mic_rate, s->mic_channels, 100, s->mic_frames, s->mic_call);
                pthread_mutex_unlock(&g_use);
            }
            memmove(plain, plain + used, pn - (unsigned)used);
            pn -= (unsigned)used;
        }
        if (used < 0) {
            say("airplay: unreadable request");
            break;
        }
    }
    session_end(s);
    session_leave(s);
    pthread_mutex_destroy(&s->ev_tx);
    free(s);
    say("airplay: session over");
    srp_ahead();   /* for the next one */
    pthread_mutex_lock(&g_m);
    if (!g_cur)   /* no other session took over */
        g_ended_at = ms_now();
    pthread_mutex_unlock(&g_m);
    return 0;
}

void airplay_drop(void)
{
    pthread_mutex_lock(&g_m);
    if (g_cur)
        g_cur->drop = 1;
    pthread_mutex_unlock(&g_m);
}

static int g_listen = -1;

static void* listen_thread(void* arg)
{
    (void)arg;
    while (!g_stop) {
        struct net_addr peer;
        const int c = net_accept(g_listen, &peer, 1000);
        struct session* s;
        pthread_t t;
        if (c == -2)
            continue;
        if (c < 0) {
            sleep_ms(200);
            continue;
        }
        cp_reached(STOP_NET);   /* the network works: the iPhone reached us */
        s = (struct session*)calloc(1, sizeof(*s));
        if (!s) {
            net_close(c);
            continue;
        }
        s->s = c;
        s->peer = peer;
        s->number = ++g_sessions;
        s->since = ms_now();
        s->ev_listen = s->ev_s = s->ntp_s = s->keepalive_s = -1;
        if (session_enter(s)) {
            net_close(c);
            free(s);
            continue;
        }
        pthread_mutex_init(&s->ev_tx, 0);
        if (pthread_create(&t, 0, session_thread, s)) {
            session_leave(s);
            net_close(c);
            pthread_mutex_destroy(&s->ev_tx);
            free(s);
            continue;
        }
        pthread_detach(t);
    }
    return 0;
}

int airplay_start(unsigned short port)
{
    pthread_t t;
    unsigned short bound = 0;
    g_listen = net_tcp_listen(port, &bound);
    if (g_listen < 0) {
        say("airplay: port %u not available", port);
        return -1;
    }
    if (pthread_create(&t, 0, listen_thread, 0))
        return -1;
    pthread_detach(t);
    srp_ahead();
    say("airplay: listening on port %u", bound);
    return 0;
}

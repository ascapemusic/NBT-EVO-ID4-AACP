/* nbt_carplay: wired CarPlay on the NBT. Common declarations of its parts (docs/CARPLAY.md in github.com/JayJay3071/nbt-android-auto).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 */
#ifndef NBT_CARPLAY_CP_H
#define NBT_CARPLAY_CP_H

#include "cp_location.h"
#include "../hide_vin.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* ---- cp_util.c: log, time, bytes, random, files ---- */

void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void hexdump(const char* what, const void* b, unsigned n);
/* NBT_VERBOSE=1: also what is private, as in nbt-aad (log_privacy.hpp) */
static inline int log_verbose(void)
{
    const char* e = getenv("NBT_VERBOSE");
    return e && !strcmp(e, "1");
}
/* the car's or the hotspot's name for the log, without the end of the VIN; good until the next call */
static inline const char* log_name(const char* name)
{
    static char b[80];
    snprintf(b, sizeof(b), "%s", name);
    if (!log_verbose())
        hide_vin(b);
    return b;
}
/* a phone's address, name of its pairing or another number of its own, for the log: only its last two characters. Behind ".." */
static inline const char* log_end(const char* id)
{
    const size_t n = strlen(id);
    return log_verbose() || n < 3 ? id : id + n - 2;
}
/* a network address for the log: by cable ours and the iPhone's are IPv6 and made from its hardware address, so only the end */
static inline const char* log_ip(const char* ip)
{
    return strchr(ip, ':') ? log_end(ip) : ip;
}
/* What the connection is doing, for the status line of the CarPlay page: "<ms> <text>" in CP_RAM "step". Only
 * forward: a step of a lower rank than the last one is not written (iAP2 may run again beside AirPlay), until cp_step_over()
 * at the end of a connection. "" = the picture is there: the page's own words again. The page asks "Trust" by itself. */
enum { STEP_USB = 1, STEP_FIRST, STEP_LINK, STEP_CHECK, STEP_WIFI, STEP_SECURE, STEP_PICTURE, STEP_READY };
void cp_step(int rank, const char* text);
void cp_step_over(void);
long long ms_now(void);
void cp_heard(void);         /* the session's iPhone sent something */
unsigned cp_silent_ms(void); /* ... that long ago */
void sleep_ms(unsigned ms);

void put16(unsigned char* p, unsigned v);
void put32(unsigned char* p, unsigned v);
unsigned get16(const unsigned char* p);
unsigned get32(const unsigned char* p);
void put16le(unsigned char* p, unsigned v);
void put32le(unsigned char* p, unsigned v);
void put64le(unsigned char* p, unsigned long long v);
unsigned get16le(const unsigned char* p);
unsigned get32le(const unsigned char* p);
void tohex(char* out, const unsigned char* b, unsigned n);   /* lower case, out: 2n+1 */

int cp_random_init(void);
void cp_random(void* out, size_t n);
int cp_rng(void* ctx, unsigned char* out, size_t n);   /* Mbed TLS f_rng */
unsigned cp_rand32(void);

/* RAM files for the rest of the head unit. /dev/shmem has no rename: ram_write writes over the old bytes in one go, then cuts. */
#ifndef CP_RAM
#define CP_RAM "/dev/shmem/nbt-carplay-"
#endif
#define NO_SOUND_FILE CP_RAM "no-sound"   /* by cable: the car refused CarPlay's sound */
#define PHONE_FILE CP_RAM "phone"         /* by cable: the iPhone's own Bluetooth address, for nbt-aad --id4-bt sound */
#ifndef CP_FOLDER   /* car.brand, carplay.name, the icons: the program's working folder */
#define CP_FOLDER "./"
#endif
int ram_write(const char* path, const void* data, unsigned n);

/* whole small files; state_*: in the persistent state directory (--state, default below) */
int file_read(const char* path, void* buf, unsigned size);   /* bytes read, -1 */
int file_write(const char* path, const void* data, unsigned n);   /* through name.tmp + rename: on the disk only, for CP_RAM ram_write */
int state_read(const char* name, void* buf, unsigned size);
int state_write(const char* name, const void* data, unsigned n);
void flag_set(const char* path, const char* text);   /* a RAM flag file (text may be 0: empty) */
void flag_clear(const char* path);

/* ---- cp_btaddr.c: the car's own Bluetooth address ---- */

#define BDADDR_FILE "/var/opt/conn/bdaddr.txt"   /* the NBT's: 12 hex digits */
/* 12 hex digits, or 6 pairs split by ':' or '-', spaces around allowed; 0 = mac and out ("02:AB:CD:00:07:64") set,
 * -1 = anything else, all zeros or all ff */
int bt_address_parse(const char* text, unsigned char mac[6], char out[18]);
int bt_address_read(const char* path, unsigned char mac[6], char out[18]);   /* -1: no file, or not an address */
/* ---- options (nbt_carplay_id4.c) ---- */

enum { STOP_IAP2, STOP_NET, STOP_AIRPLAY };   /* cp_reached() */

struct cp_options {
    int width, height, fps;            /* the screen offered to the iPhone */
    int width_mm, height_mm;
    int right_hand_drive;              /* the dock on the driver's side (cp_airplay.c) */
    int mini;                          /* "MINI screen": the view area 1200 wide, 40 px in (cp_airplay.c) */
    const char* state_dir;
    const char* fifo;                  /* H.264 Annex B for nbt_decoder */
    const char* input;                 /* key lines from nbt_knob */
    const char* dump;                  /* H.264 copy */
    const char* audio_dump;            /* directory: one WAV per audio stream */
    int audio, mic;
    int wireless;                      /* the iPhone is on Wi-Fi: compressed sound (cp_codec.c) */
    const char* media_out;             /* A2I input */
    int telephony;   /* call audio offered over CarPlay (without it iOS offers no CarPlay audio at all) */
    const char* bt_address;        /* the car's own Bluetooth address ("02:AB:CD:00:07:64": read from a file,
                                    * nbt_carplay_id4.c); 0 = none: iOS gets a made-up one */
    unsigned char bt_mac[6];       /* the same, as bytes */
    int power_ma;                      /* PowerSourceUpdate: current offered to the iPhone (mA); 0 = no charging */
    unsigned short link_port;          /* iDrive 4: nbt-aad on 127.0.0.1, instead of fifo and input (cp_link.c); 0 = off */
    const char* nav_state;             /* directions for the cluster; 0 = CP_RAM "nav.state" */
    const char* device_id;             /* /info deviceID; 0 = the made-up one */
    const char* name;                  /* --name: what the iPhone calls this car; 0 = car_name() decides */
};
extern struct cp_options g_opt;
extern volatile int g_stop;            /* the whole program ends */
void cp_reached(int step);             /* this step works */

/* ---- cp_acp.c: the car's Apple authentication chip ---- */

int acp_open(void);
int acp_cert(const unsigned char** cert, unsigned* n);
int acp_sign(const unsigned char* challenge, unsigned clen, unsigned char* sig, unsigned* slen);
int acp_major(void);   /* authentication protocol major version (2 = 2.0B/C: SHA-1 digests) */

/* ---- cp_net_*.c: sockets on the iPhone link (lwIP) or the host's (tests) ---- */

struct net_addr {
    unsigned char ip[16];   /* IPv6, or IPv4 in the first 4 bytes (v4 = 1) */
    int v4;
    unsigned short port;
};
int net_init(void);
/* cp_net_posix.c only. net_bind_to: every socket on this IPv4 address instead of loopback. net_share_port: net_tcp_listen
 * with port 0 gives out the main port again, and the main listener sorts the connections (the car's firewall lets the
 * hotspot in on three ports only) */
void net_use_cable(void);   /* cp_net_two.c: from here on lwIP on the iPhone's cable, not the car's own stack */
void net_use_stick(void);   /* ... on the USB Wi-Fi stick's network (cp_wifi.c) */
int net_bind_to(const char* ipv4);
void net_share_port(int on);
int net_tcp_listen(unsigned short port, unsigned short* bound);
int net_accept(int s, struct net_addr* peer, int timeout_ms);       /* socket, -2 timeout, -1 error */
/* With one port for all: what tells this listener's connection from the others'. NET_QUIET (as it is without this): we speak
 * first there; NET_SPEAKS: the iPhone does; NET_SEALED: it is the one whose first bytes mine() knows by the key (1 yes, 0 no, -1 not
 * enough yet). A connection that says nothing while one of each of the last two is waited for is kept until it is clear */
enum { NET_QUIET, NET_SPEAKS, NET_SEALED };
typedef int (*net_mine_fn)(const unsigned char key[32], const unsigned char* b, unsigned n);
void net_listen_kind(int s, int kind, net_mine_fn mine, const unsigned char key[32]);
int net_same_ip(const struct net_addr* a, const struct net_addr* b);
/* This listener is for that device alone (its address, any port). net_listen_only: with one port for all, others do not get
 * its place; net_accept_from: net_accept, and a connection from another address is closed (-2) */
void net_listen_only(int s, const struct net_addr* who);
int net_accept_from(int s, const struct net_addr* who, struct net_addr* peer, int timeout_ms);
void net_listen_stop(int s);   /* this listener waits for nobody any more: with one port for all, what comes is the next one's. net_close still has to follow */
int net_recv(int s, void* b, int n, int timeout_ms);                /* bytes, 0 closed, -1 error, -2 timeout */
int net_recv_all(int s, void* b, int n, int timeout_ms);            /* 0, -1 */
int net_send(int s, const void* b, int n);                          /* 0, -1 */
void net_set_send_timeout(int s, int ms);                           /* net_send gives up (-1) after this long */
int net_udp(unsigned short port, unsigned short* bound);
/* cp_net_posix.c only: iDrive 4's firewall lets UDP from the hotspot in on port 53 alone, so every audio stream's data and
 * control port is that one: one socket, and each packet goes to all open places until they have claimed their
 * senders (net_udp_claim: the packet was authentic there). net_udp_in: a port the iPhone sends sound to (control: 1) */
int net_share_udp(unsigned short port);                              /* 0 = the socket is there */
int net_udp_in(int control, unsigned short* bound);
void net_udp_claim(int s, const struct net_addr* from);
int net_recvfrom(int s, void* b, int n, int timeout_ms, struct net_addr* from);
int net_sendto(int s, const void* b, int n, const struct net_addr* to);
int net_peer(int s, struct net_addr* a);
void net_close(int s);
const char* net_text(const struct net_addr* a, char* buf, unsigned size);

/* ---- cp_ncm.c: the CDC NCM link (NTB16) and its lwIP interface ---- */

typedef int (*ncm_send_fn)(void* ctx, const unsigned char* block, unsigned n);
int ncm_start(const unsigned char mac[6], unsigned packet, ncm_send_fn send, void* ctx);
void ncm_input(const unsigned char* data, unsigned n);   /* bytes from the bulk IN pipe */
const char* ncm_address(void);                           /* our link-local IPv6 address as text */
void ncm_counts(unsigned long long* in, unsigned long long* out);   /* frames */

/* ---- cp_iap2.c (iAP2 over the carkit service) ---- */

/* over a USB Wi-Fi stick: CarPlayStartSession waits for the iPhone to be on the network (cp_iap2.c, stick_start) */
struct iap2_stick {
    int (*up)(void);            /* the network is there; without it the iAP2 link ends */
    long long (*heard)(void);   /* ms_now() of the last packet from the iPhone, 0 */
    long long (*lease)(void);   /* ... of its DHCP address, 0 */
    void (*ask)(void);          /* asks the iPhone for a sign of life */
    int (*reached)(void);       /* it has opened an AirPlay connection since the link began */
};
struct iap2_carplay {
    const char* address;     /* our IPv6 address on the NCM link */
    unsigned port;           /* AirPlay */
    const char* mac;         /* "aa:bb:cc:dd:ee:ff" */
    const char* public_key;  /* hex Ed25519 */
    const char* source_version;
    unsigned ncm_interface;  /* the NCM control interface (USB host transport component) */
    /* wireless (iAP2 over Bluetooth): address is IPv4 on the car's hotspot */
    int wireless;
    const char *ssid, *passphrase;
    unsigned channel;
    unsigned char bssid[6];
    const struct iap2_stick* stick;   /* 0: the car's hotspot */
    int air;                          /* the link is inside the CarPlay session, which runs already (cp_iap2_air.c) */
    int (*leave)(void);               /* 0, or asked all the time: 1 = the link is to end */
};

struct stream;
int iap2_run(struct stream* s, const struct iap2_carplay* cp);   /* until the link ends */
extern volatile int iap2_call;   /* the iPhone's call (4155): 0 none, 1 sending, 2 ringing, 3 connecting, 4 active, 5 held, 6 ending */
int iap2_route(void);   /* -1 no route guidance, else whether the iPhone says its app shows it (5201, 15) */
int usb_gone(void);                                              /* cp_usb.c: the iPhone was unplugged */

/* ---- cp_airplay.c ---- */

/* cp_iap2_air.c: iAP2 inside the CarPlay session. A link has a number, never 0 */
int air_wanted(void);
int air_open(const unsigned char from_key[32], const unsigned char to_key[32], const struct net_addr* who, unsigned short* port);
void air_close(void);
unsigned air_waiting(void);             /* one that nobody has taken yet */
void air_take(unsigned number);
void air_drop(unsigned number);         /* no more of it */
int air_read(unsigned number, unsigned char* b, unsigned n, unsigned ms);   /* as stream_read_some: bytes, 0 = nothing, -1 = over */
int air_write(unsigned number, const unsigned char* b, unsigned n);         /* 0, -1 */
int airplay_iap_send(const unsigned char* b, unsigned n);                   /* cp_airplay.c: to the iPhone */

#define AIRPLAY_PORT 7000
#define SOURCE_VERSION "950.7.1"
int airplay_identity(void);             /* load or make the Ed25519 identity */
const char* car_name(void);             /* the name the iPhone shows: --name, carplay.name or the car brand */
const char* airplay_public_hex(void);
int airplay_start(unsigned short port);
void airplay_hid(unsigned uid, const unsigned char* report, unsigned n);
void airplay_siri(void);
void airplay_key_frame(void);
void airplay_request_ui(const char* url);   /* CarPlay opens the app of this URL: nowplaying:, mobilephone:, maps: */
void airplay_home_poll(void);            /* watch thread: the screen back after the BMW icon (cp_airplay.c) */
int airplay_event_backlog(void);     /* our messages the iPhone has not answered yet */
int airplay_connected(void);            /* the event channel is up */
void airplay_night_poll(void);          /* once a second: the iPhone's light or dark (cp_airplay.c) */
void airplay_drop(void);                /* ends the session; the iPhone comes again */
long long airplay_ended_at(void);       /* ms_now() when the last session ended with none since, else 0 */

#define HID_KNOB 0x2a2a2a2bu
#define HID_MEDIA 0x2a2a2a2cu
#define HID_PHONE 0x2a2a2a2du

/* ---- cp_screen.c ---- */

int screen_open(const unsigned char key[32], const struct net_addr* who, unsigned short* port);   /* who: the iPhone, nobody else gets in */
void screen_close(void);
unsigned screen_change(void);           /* grows with every change of the picture (back_home.h) */

/* ---- cp_audio.c / cp_mic.c ---- */

int audio_start(void);    /* the A2I outputs */
void audio_stop(void);
int audio_stream_open(int type, const char* audio_type, unsigned long long format, unsigned long long connection,
                      const unsigned char key[32], unsigned short* data_port, unsigned short* control_port);
void audio_stream_control(int type, unsigned short port);   /* the iPhone's control port: lost packets are asked for there */
void audio_stream_close(int type);   /* -1: all */
void audio_session(int on);          /* iDrive 4: the flag for the Bluetooth helper */
void audio_link(int answer);         /* iDrive 4: LINK_SOUND's answers */
void audio_level(int level, int min);   /* iDrive 4: the car's volume for CarPlay's sound, and the lowest it goes to */
int audio_far_level(void);           /* the far end of a call, as it goes to the speakers now (0: none) */
extern volatile int audio_playing;   /* the iPhone's playback state (iAP2 NowPlaying); -1: its reports have ended */
int audio_media_on(void);            /* whether music plays now: as reported, without reports as it arrives */
void audio_reports_over(void);       /* the iAP2 link has ended */
void audio_set_playing(int playing);
void audio_media_pause(void);        /* a pause key: queued media dropped, arriving media ignored until it plays again */
void audio_media_resume(void);
void audio_media_skip(void);         /* next / previous */
void audio_main_audio_active(void);  /* modesChanged gave the main sound to the iPhone */
/* cp_codec.c: format bits, decoders (AAC-LC, Opus), the Opus encoder for the microphone */
enum { CODEC_NONE, CODEC_LPCM, CODEC_AAC_LC, CODEC_OPUS };
int audio_format(unsigned long long format, int* codec, int* rate, int* channels);   /* 0 = taken */
const char* codec_name(int codec);
struct decoder;
struct decoder* decoder_open(int codec, int rate, int channels);
int decoder_rate(const struct decoder* d);       /* of the output */
int decoder_channels(const struct decoder* d);
int decoder_run(struct decoder* d, const unsigned char* in, unsigned n, short* out, unsigned max_frames);   /* frames; out: 2 * max_frames */
void decoder_close(struct decoder* d);
struct encoder;
struct encoder* encoder_open(int rate, int channels);
int encoder_run(struct encoder* e, const short* pcm, unsigned frames, unsigned char* out, unsigned max);   /* bytes */
void encoder_close(struct encoder* e);
int airplay_in_call(void);           /* the iPhone's last modesChanged: in a phone call, over CarPlay or Bluetooth */
int airplay_in_speech(void);         /* the same: Siri listens, thinks or speaks */
int audio_call_on(void);             /* a CarPlay call stream (100 / "telephony") is open */
void input_poll(long long now_ms);   /* cp_input.c, watch thread: play held back during a call */
struct bp;
void audio_feedback(struct bp* streams, unsigned long long ntp);
void mic_start(const struct net_addr* to, const unsigned char key[32], int codec, int rate, int channels, int payload_type,
               int frames_per_packet, int call);
void mic_stop(void);

/* ---- cp_input.c: nbt_knob's key lines ---- */

void input_start(void);
void input_session(void);   /* a new session: no button is down */
void input_line(const char* l);   /* one line, without its end; a turn waits for input_turns() */
enum { INPUT_TURNS_MS = 40 };
int input_turns(void);   /* same thread: sends the turns; 1 = they wait for the iPhone, ask again in INPUT_TURNS_MS */
void input_media_pause(void);     /* the media key pause, from us */

/* ---- cp_link.c: the connection to nbt-aad (picture out, keys in), iDrive 4 ---- */

enum { LINK_UP = 'C', LINK_DOWN = 'E', LINK_CONFIG = 'P', LINK_FRAME = 'V', LINK_EXIT = 'X',   /* to nbt-aad */
       LINK_SOUND = 'A',   /* to it: 1 / 0 the car plays CarPlay's sound / no longer; from it: LINK_SOUND_* */
       LINK_LEVEL = 'L',   /* from it: the car's volume for CarPlay's sound, its minimum (a byte each) */
       LINK_KEY = 'K', LINK_KEYFRAME = 'F', LINK_SHOWN = 'S', LINK_REFUSED = 'N', LINK_DROP = 'D' };   /* from it */
enum { LINK_SOUND_OFF = 1, LINK_SOUND_ON, LINK_SOUND_FAILED, LINK_SOUND_LEFT, LINK_SOUND_ANEW };   /* ANEW: only here */
int link_start(void);
int link_send(int type, const void* data, unsigned n);   /* 0, -1 = nobody there */
int link_hidden(void);                                   /* iDrive has the screen */

/* the car's position for the iPhone (cp_loc_feed.c; off: every call after location_start does nothing) */
void location_start(void);                              /* reads the switch */
int location_enabled(void);                             /* on, and the head unit knows the time */
int location_offers(void);                              /* LOC_PASCD when the car gives its speed right now */
void location_request(struct loc_link* k, unsigned kinds);
int location_wait(const struct loc_link* k, int max_ms);   /* ms to the next sentence, at most max_ms */
unsigned location_due(struct loc_link* k, char out[LOC_MAX][LOC_SENTENCE]);

#endif

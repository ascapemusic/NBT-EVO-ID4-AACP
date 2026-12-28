/* nbt_carplay: wired CarPlay on the NBT. Common declarations of its parts (docs/CARPLAY.md in github.com/JayJay3071/nbt-android-auto).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 */
#ifndef NBT_CARPLAY_CP_H
#define NBT_CARPLAY_CP_H

#include <stddef.h>

/* ---- cp_util.c: log, time, bytes, random, files ---- */

void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void hexdump(const char* what, const void* b, unsigned n);
/* What the connection is doing, for the status line of the CarPlay page: "<ms> <text>" in CP_RAM "step". Only
 * forward: a step of a lower rank than the last one is not written (iAP2 may run again beside AirPlay), until cp_step_over()
 * at the end of a connection. "" = the picture is there: the page's own words again. The page asks "Trust" by itself. */
enum { STEP_USB = 1, STEP_FIRST, STEP_LINK, STEP_CHECK, STEP_WIFI, STEP_SECURE, STEP_PICTURE, STEP_READY };
void cp_step(int rank, const char* text);
void cp_step_over(void);
long long ms_now(void);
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
#ifndef CP_FOLDER   /* car.brand, carplay.name, the icons: the program's working folder */
#define CP_FOLDER "./"
#endif
int ram_write(const char* path, const void* data, unsigned n);

/* whole small files; state_*: in the persistent state directory (--state, default below) */
int file_read(const char* path, void* buf, unsigned size);   /* bytes read, -1 */
int file_write(const char* path, const void* data, unsigned n);   /* through name.tmp + rename */
int state_read(const char* name, void* buf, unsigned size);
int state_write(const char* name, const void* data, unsigned n);
void flag_set(const char* path, const char* text);   /* a RAM flag file (text may be 0: empty) */
void flag_clear(const char* path);

/* ---- cp_vin.c: the end of the car's VIN, for the name the iPhone shows ---- */

/* 0 = out holds the VIN's last five characters (the head unit's diagnostic server, else the ones kept from it), -1 none */
int car_vin5(char out[6]);
/* the car's maker from its VIN, as last read (car.brand.vin): 0 BMW, 1 MINI, 2 Rolls-Royce, -1 not read yet */
int car_vin_brand(void);
/* nbt_carplay --read-vin (boot.sh, in the background): asks until the head unit's diagnostic server answers, every 5 s
 * for up to 3 minutes; 0 = answered, or already read in this boot */
int car_vin_boot(void);

/* ---- cp_btaddr.c: the car's own Bluetooth address ---- */

#define BDADDR_FILE "/var/opt/conn/bdaddr.txt"   /* the NBT's: 12 hex digits */
/* 12 hex digits, or 6 pairs split by ':' or '-', spaces around allowed; 0 = mac and out ("02:AB:CD:00:07:64") set,
 * -1 = anything else, all zeros or all ff */
int bt_address_parse(const char* text, unsigned char mac[6], char out[18]);
int bt_address_read(const char* path, unsigned char mac[6], char out[18]);   /* -1: no file, or not an address */
#define BT_AUDIO_HELPER "./nbt_btaudio"   /* the runtime directory, nbt_carplay's working directory */
/* the iPhone's disableBluetooth (deviceID "02:ab:cd:00:05:a8"): start nbt_btaudio once, which keeps its Bluetooth
 * audio (A2DP) on the car closed until the iPhone's first CarPlay media stream and connects it again when CarPlay is
 * over, calls stay; 0 started or not wanted
 * (--keep-bt-audio), -1 no address / no helper */
int bt_audio_drop(const char* device_id);
/* a call comes over CarPlay while the car's phone has it: its phone link (HFP) closed once; the car connects it again by
 * itself and iOS then moves the call to the car's phone. Waits up to wait_ms for the close; 0 closed, -1 not */
int bt_call_begin(int wait_ms);
void bt_call_poll(long long now_ms, int call_on);   /* watch thread, every 200 ms */
void bt_audio_media(void);   /* cp_audio.c: a CarPlay media stream opened: nbt_btaudio stops closing (SIGUSR2) */
/* watch thread, every 200 ms: the iPhone plays (iap2_playing) with no CarPlay media stream (audio_media_on) for
 * 1.5 s: nbt_btaudio closes the Bluetooth audio at once (SIGUSR1), once per play */
void bt_audio_poll(long long now_ms, int playing, int media_on);

/* ---- options (nbt_carplay_id4.c) ---- */

enum { STOP_NONE, STOP_USB, STOP_IAP2, STOP_NET, STOP_AIRPLAY, STOP_VIDEO };
/* --calls: how call audio is offered (0 = in full, as in 1.2) */
enum { CALLS_FULL, CALLS_REFUSE, CALLS_REFUSE_ERROR, CALLS_FORMAT_ONLY, CALLS_LATENCY_ONLY, CALLS_REFUSE_CELLULAR };

struct cp_options {
    int width, height, fps;            /* the screen offered to the iPhone */
    int width_mm, height_mm;
    int right_hand_drive;              /* the dock on the driver's side (cp_airplay.c) */
    int mini;                          /* "MINI screen": the view area 1200 wide, 40 px in (cp_airplay.c) */
    int stop_after;                    /* STOP_*: debugging, step by step */
    int seconds;                       /* with stop_after: how long that step runs */
    const char* state_dir;
    const char* fifo;                  /* H.264 Annex B for nbt_decoder */
    const char* input;                 /* key lines from nbt_knob */
    const char* pcap;                  /* NCM frames */
    const char* dump;                  /* H.264 copy */
    const char* audio_dump;            /* directory: one WAV per audio stream */
    int audio, mic;
    int wireless;                      /* the iPhone is on Wi-Fi: compressed sound (cp_codec.c) */
    const char* media_out, *prompt_out;   /* A2I inputs: media, prompts (0 = none) */
    unsigned aux_source;               /* the car's main source of our media input (f6) */
    int knob_invert;
    int telephony;   /* call audio offered over CarPlay (default; --no-telephony: left out, which also loses all CarPlay audio) */
    int calls;       /* --calls MODE, test 2026-12-09: CALLS_* below */
    int no_call_updates;   /* --no-call-updates, test 2026-12-10: iAP2 4154 / 4157 not sent */
    const char* bt_address;        /* the car's own Bluetooth address ("02:AB:CD:00:07:64": BDADDR_FILE, or
                                    * --bt-address); 0 = none (--bt-address none, or no file): iOS gets a made-up one */
    unsigned char bt_mac[6];       /* the same, as bytes */
    int bt_audio_drop;             /* close the iPhone's Bluetooth audio when it asks: 1 once (default), 0 never
                                    * (--keep-bt-audio), 2 until it plays over CarPlay (--hold-bt-audio) */
    int power_ma;                      /* PowerSourceUpdate: current offered to the iPhone (mA); 0 = no charging */
    unsigned short link_port;          /* iDrive 4: nbt-aad on 127.0.0.1, instead of fifo and input (cp_link.c); 0 = off */
    const char* nav_state;             /* directions for the cluster; 0 = CP_RAM "nav.state" */
    const char* device_id;             /* /info deviceID; 0 = the made-up one */
    const char* name;                  /* --name: what the iPhone calls this car; 0 = car_name() decides */
};
extern struct cp_options g_opt;
extern volatile int g_stop;            /* the whole program ends */
void cp_reached(int step);             /* a --stop-after step is done */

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
int net_bind_to(const char* ipv4);
void net_share_port(int on);
int net_tcp_listen(unsigned short port, unsigned short* bound);
int net_accept(int s, struct net_addr* peer, int timeout_ms);       /* socket, -2 timeout, -1 error */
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
int ncm_start(const unsigned char mac[6], ncm_send_fn send, void* ctx);
void ncm_input(const unsigned char* data, unsigned n);   /* bytes from the bulk IN pipe */
const char* ncm_address(void);                           /* our link-local IPv6 address as text */
void ncm_counts(unsigned long long* in, unsigned long long* out);   /* frames */
void ncm_pcap(const char* path);

/* ---- cp_iap2.c (iAP2 over the carkit service) ---- */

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
};

struct stream;
int iap2_run(struct stream* s, const struct iap2_carplay* cp);   /* until the link ends */
extern volatile int iap2_call;   /* the iPhone's call (4155): 0 none, 1 sending, 2 ringing, 3 connecting, 4 active, 5 held, 6 ending */
int iap2_route(void);   /* -1 no route guidance, else whether the iPhone says its app shows it (5201, 15) */
int iap2_playing(void);                                          /* the iPhone's last playback state was "playing" */
int usb_gone(void);                                              /* cp_usb.c: the iPhone was unplugged */

/* ---- cp_airplay.c ---- */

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

int screen_open(const unsigned char key[32], unsigned short* port);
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
int audio_far_level(void);           /* the far end of a call, as it goes to the speakers now (0: none) */
extern volatile int audio_playing;   /* the iPhone's playback state (iAP2 NowPlaying) */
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
int decoder_run(struct decoder* d, const unsigned char* in, unsigned n, short* out, unsigned max_frames);   /* frames */
void decoder_close(struct decoder* d);
struct encoder;
struct encoder* encoder_open(int rate, int channels);
int encoder_run(struct encoder* e, const short* pcm, unsigned frames, unsigned char* out, unsigned max);   /* bytes */
void encoder_close(struct encoder* e);
int airplay_in_call(void);           /* the iPhone's last modesChanged: in a phone call, over CarPlay or Bluetooth */
int audio_call_on(void);             /* a CarPlay call stream (100 / "telephony") is open */
void input_poll(long long now_ms);   /* cp_input.c, watch thread: play held back during a call */
int audio_media_on(void);            /* a CarPlay media stream (100 / "media") is open */
struct bp;
void audio_feedback(struct bp* streams, unsigned long long ntp);
void mic_start(const struct net_addr* to, const unsigned char key[32], int codec, int rate, int channels, int payload_type,
               int frames_per_packet, int call);
void mic_stop(void);

/* ---- cp_input.c: nbt_knob's key lines ---- */

void input_start(void);
void input_line(const char* l);   /* one line, without its end; a turn waits for input_turns() */
enum { INPUT_TURNS_MS = 40 };
int input_turns(void);   /* same thread: sends the turns; 1 = they wait for the iPhone, ask again in INPUT_TURNS_MS */
void input_media_pause(void);     /* the media key pause, from us */

/* ---- cp_link.c: the connection to nbt-aad (picture out, keys in), iDrive 4 ---- */

enum { LINK_UP = 'C', LINK_DOWN = 'E', LINK_CONFIG = 'P', LINK_FRAME = 'V', LINK_EXIT = 'X',   /* to nbt-aad */
       LINK_SOUND = 'A',   /* to it: 1 / 0 the car plays CarPlay's sound / no longer; from it: LINK_SOUND_* */
       LINK_KEY = 'K', LINK_KEYFRAME = 'F', LINK_SHOWN = 'S', LINK_REFUSED = 'N' };              /* from it */
enum { LINK_SOUND_OFF = 1, LINK_SOUND_ON, LINK_SOUND_FAILED, LINK_SOUND_LEFT, LINK_SOUND_ANEW };   /* ANEW: only here */
int link_start(void);
int link_send(int type, const void* data, unsigned n);   /* 0, -1 = nobody there */
int link_hidden(void);                                   /* iDrive has the screen */

#endif

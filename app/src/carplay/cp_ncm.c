/* nbt_carplay: the iPhone's CDC NCM network link (step a): NTB16 blocks <-> Ethernet frames <-> lwIP.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * In the CarPlay USB configuration the iPhone offers a CDC NCM function. CarPlay runs over IPv6 link-local
 * addresses on it: ours is made from the MAC address (the NCM descriptor's iMACAddress, as xcertplay uses it), and
 * we tell the iPhone that address in CarPlayStartSession. Frames travel in NTB16 transfer blocks (one Ethernet frame
 * per block from us, as xcertplay / LIVI; a block of a multiple of 512 bytes gets one pad byte so it ends with a
 * short USB packet). Incoming blocks are cut into frames and handed to lwIP. --pcap FILE writes every frame both
 * ways (Wireshark).
 */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "lwip/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/ip6_addr.h"
#include "lwip/mld6.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/tcpip.h"
#include "netif/ethernet.h"
#include "cp.h"

#define NTH16 0x484d434eu   /* "NCMH" */
#define NDP16 0x304d434eu   /* "NCM0" */

static struct netif g_netif;
static unsigned char g_mac[6];
static ncm_send_fn g_send;
static void* g_ctx;
static pthread_mutex_t g_tx = PTHREAD_MUTEX_INITIALIZER;
static unsigned g_seq, g_again, g_lost;
static char g_address[64];
static unsigned char g_rx[65536 + 2048];
static unsigned g_rxn;
static unsigned long long g_frames_in, g_frames_out;
static volatile int g_up;   /* the network interface exists; the readers start before it (nbt_carplay_id4.c) */
static FILE* g_pcap;
static pthread_mutex_t g_pcap_m = PTHREAD_MUTEX_INITIALIZER;

void ncm_pcap(const char* path)
{
    unsigned char h[24];
    g_pcap = fopen(path, "wb");
    if (!g_pcap) {
        say("ncm: %s could not be written", path);
        return;
    }
    put32le(h, 0xa1b2c3d4u);
    put16le(h + 4, 2);
    put16le(h + 6, 4);
    put32le(h + 8, 0);
    put32le(h + 12, 0);
    put32le(h + 16, 65535);
    put32le(h + 20, 1);   /* Ethernet */
    fwrite(h, 1, sizeof(h), g_pcap);
    fflush(g_pcap);
}

static void pcap_frame(const unsigned char* f, unsigned n)
{
    unsigned char h[16];
    const long long t = ms_now();
    if (!g_pcap)
        return;
    put32le(h, (unsigned)(t / 1000));
    put32le(h + 4, (unsigned)(t % 1000) * 1000);
    put32le(h + 8, n);
    put32le(h + 12, n);
    pthread_mutex_lock(&g_pcap_m);
    fwrite(h, 1, sizeof(h), g_pcap);
    fwrite(f, 1, n, g_pcap);
    fflush(g_pcap);
    pthread_mutex_unlock(&g_pcap_m);
}

/* --- lwIP -> USB: one frame in one NTB16 block ---
 * The iPhone 18 Pro does not take USB packets with certain spots (cp_usb.c): 7 equal levels on the line, only high ones,
 * with certain levels around them. A bit more or less anywhere before turns every level behind it over, up to the end of
 * the USB packet. So a block that is not taken is sent again with the frame further back, behind 4 to 508 bytes of
 * padding: the packets' borders fall elsewhere, and the last padding byte turns the levels over every other time.
 * Two spots close together can need opposite levels: then no padding helps (car 2026-12-16: a frame of 1514 bytes not
 * through in 5 times 105 ways, 8 s lost at the start). A TCP frame is therefore cut into smaller TCP segments. In every
 * frame the IPv6 flow label (in no checksum, read by nobody here) and, for TCP, the hop limit change too, which turns the
 * levels over between the headers. A bare acknowledgement is soon given up: the next one says the same and more. */
enum { WAYS_BIG = 4, WAYS_PIECE = 3, WAYS_ACK = 8, PIECE = 400, OUT_MS = 1500, OUT_OTHER_MS = 400 };
static unsigned g_ways;   /* refused ways of the frame being sent */

/* the line level after n bytes (NRZI, a bit stuffed in after six ones), as USB sends them */
static int line_level(const unsigned char* b, unsigned n)
{
    int level = 0, ones = 0, k;
    for (; n; --n, ++b)
        for (k = 0; k < 8; ++k) {
            if (*b >> k & 1)
                ++ones;
            else {
                level ^= 1;
                ones = 0;
            }
            if (ones == 6) {
                level ^= 1;
                ones = 0;
            }
        }
    return level;
}

/* 0 = sent, 1 = refused in all the ways (or until the time is over), -1 = the pipe failed */
static int send_frame(const unsigned char* frame, unsigned n, unsigned ways, long long until)
{
    unsigned char block[28 + 512 + 1600];
    unsigned len, pad = 0, again;
    int r, level = 0;
    const unsigned seq = g_seq++;
    for (again = 0;; ++again) {
        if (again)
            pad = again == 1 ? 4 : 4 * (1 + (again * 37) % 127);
        memset(block + 28, 0, pad);
        memcpy(block + 28 + pad, frame, n);
        if (again > 1 && n >= 54 && frame[12] == 0x86 && frame[13] == 0xdd) {
            block[28 + pad + 16] = (unsigned char)(again * 73);
            block[28 + pad + 17] = (unsigned char)(again * 151);
            if (frame[20] == 6)
                block[28 + pad + 21] = (unsigned char)(frame[21] - (again >> 1 & 1));
        }
        len = 28 + pad + n;
        put32le(block, NTH16);
        put16le(block + 4, 12);
        put16le(block + 6, seq & 0xffff);
        put16le(block + 8, len + (len % 512 == 0));
        put16le(block + 10, 12);
        put32le(block + 12, NDP16);
        put16le(block + 16, 16);
        put16le(block + 18, 0);
        put16le(block + 20, 28 + pad);
        put16le(block + 22, n);
        put16le(block + 24, 0);
        put16le(block + 26, 0);
        if (!again)
            level = line_level(block, 28);
        else {
            block[28 + pad - 1] = 1;
            if (line_level(block, 28 + pad) != (level ^ (int)(again & 1)))
                block[28 + pad - 1] = 3;
        }
        if (len % 512 == 0)
            block[len++] = 0;
        r = g_send(g_ctx, block, len);
        if (r != 1)
            return r ? -1 : 0;
        ++g_ways;
        if (again + 1 >= ways || ms_now() > until)
            return 1;
    }
}

/* a TCP frame in pieces, each a whole segment; halves of a piece that is not taken. *pieces counts them. */
static int send_pieces(const unsigned char* frame, unsigned n, unsigned head, long long until, unsigned* pieces)
{
    unsigned char part[14 + 40 + 60 + PIECE];
    const unsigned tcp = 54, all = n - head;
    unsigned at = 0, size = PIECE, i;
    while (at < all) {
        const unsigned long seq = ((unsigned long)get16(frame + tcp + 4) << 16 | get16(frame + tcp + 6)) + at;
        unsigned long sum = 6;
        unsigned k = all - at < size ? all - at : size;
        int r;
        memcpy(part, frame, head);
        memcpy(part + head, frame + head + at, k);
        put16(part + 18, head - tcp + k);                       /* IPv6 payload length */
        put32(part + tcp + 4, (unsigned)(seq & 0xfffffffful));
        if (at + k < all)
            part[tcp + 13] &= (unsigned char)~0x09;             /* FIN and PSH only on the last one */
        put16(part + tcp + 16, 0);
        sum += head - tcp + k;
        for (i = 22; i < head + k; i += 2)                      /* both addresses, the header, the data */
            sum += (unsigned long)part[i] << 8 | (i + 1 < head + k ? part[i + 1] : 0);
        while (sum >> 16)
            sum = (sum & 0xffff) + (sum >> 16);
        put16(part + tcp + 16, (unsigned)(~sum & 0xffff));
        r = send_frame(part, head + k, k > 1 ? WAYS_PIECE : 40, until);
        if (r < 0 || (r && ms_now() > until))
            return r;
        if (r) {
            if (k == 1)
                return 1;
            size = (k + 1) / 2;
            continue;
        }
        ++*pieces;
        at += k;
        size = PIECE;
    }
    return 0;
}

static err_t link_output(struct netif* netif, struct pbuf* p)
{
    unsigned char frame[1600];
    const unsigned n = p->tot_len;
    unsigned head = 0, pieces = 0, ways = 1000;
    long long t0;
    int r;
    (void)netif;
    if (n > sizeof(frame))
        return ERR_BUF;
    pbuf_copy_partial(p, frame, (u16_t)n, 0);
    /* IPv6 with TCP right behind it, and more than one byte of data: can be cut */
    if (n >= 74 && frame[12] == 0x86 && frame[13] == 0xdd && frame[20] == 6 && 54 + get16(frame + 18) == n) {
        head = 54 + 4 * (frame[54 + 12] >> 4);
        if (n == head && frame[54 + 13] == 0x10)
            ways = WAYS_ACK;
        if (head < 74 || n < head + 2 || frame[54 + 13] & 0x26)   /* no SYN, RST, URG */
            head = 0;
    }
    pthread_mutex_lock(&g_tx);
    pcap_frame(frame, n);
    g_ways = 0;
    t0 = ms_now();
    r = send_frame(frame, n, head ? WAYS_BIG : ways, t0 + (head ? OUT_MS : OUT_OTHER_MS));
    if (r == 1 && head)
        r = send_pieces(frame, n, head, t0 + OUT_MS, &pieces);
    if (g_ways && (r ? g_lost++ < 100 : g_again++ < 40))
        say("ncm: a frame of %u bytes went %s after %u other ways, %u pieces, %lld ms", n, r ? "NOT" : "through", g_ways,
            pieces, ms_now() - t0);
    ++g_frames_out;
    pthread_mutex_unlock(&g_tx);
    if (g_frames_out == 1)
        say("ncm: first frame out (%u bytes)", n);
    return r ? ERR_IF : ERR_OK;
}

static err_t netif_setup(struct netif* netif)
{
    netif->name[0] = 'n';
    netif->name[1] = 'c';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, g_mac, 6);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHERNET | NETIF_FLAG_MLD6 | NETIF_FLAG_LINK_UP;
    netif->output_ip6 = ethip6_output;
    netif->linkoutput = link_output;
    return ERR_OK;
}

int ncm_start(const unsigned char mac[6], ncm_send_fn send, void* ctx)
{
    memcpy(g_mac, mac, 6);
    g_send = send;
    g_ctx = ctx;
    LOCK_TCPIP_CORE();
    if (!netif_add_noaddr(&g_netif, 0, netif_setup, tcpip_input)) {
        UNLOCK_TCPIP_CORE();
        say("ncm: no network interface");
        return -1;
    }
    g_up = 1;
    netif_set_default(&g_netif);
    netif_set_up(&g_netif);
    netif_set_link_up(&g_netif);
    netif_create_ip6_linklocal_address(&g_netif, 1);
    netif_ip6_addr_set_state(&g_netif, 0, IP6_ADDR_PREFERRED);
    snprintf(g_address, sizeof(g_address), "%s", ip6addr_ntoa(netif_ip6_addr(&g_netif, 0)));
    UNLOCK_TCPIP_CORE();
    {   /* lower case, as xcertplay writes it */
        char* c;
        for (c = g_address; *c; ++c)
            if (*c >= 'A' && *c <= 'F')
                *c = (char)(*c - 'A' + 'a');
    }
    say("ncm: interface up, MAC %02x:%02x:%02x:%02x:%02x:%02x, address %s", mac[0], mac[1], mac[2], mac[3], mac[4],
        mac[5], g_address);
    return 0;
}

void ncm_counts(unsigned long long* in, unsigned long long* out)
{
    *in = g_frames_in;
    *out = g_frames_out;
}

const char* ncm_address(void)
{
    return g_address;
}

static void frame_in(const unsigned char* f, unsigned n)
{
    struct pbuf* p;
    if (n < 14 || n > 1600)
        return;
    pcap_frame(f, n);
    if (++g_frames_in == 1)
        say("ncm: first frame in (%u bytes, from %02x:%02x:%02x:%02x:%02x:%02x, type %04x)%s", n, f[6], f[7], f[8],
            f[9], f[10], f[11], get16(f + 12), g_up ? "" : ", before the interface: dropped");
    if (!g_up)
        return;
    p = pbuf_alloc(PBUF_RAW, (u16_t)n, PBUF_POOL);
    if (!p)
        return;
    pbuf_take(p, f, (u16_t)n);
    if (g_netif.input(p, &g_netif) != ERR_OK)
        pbuf_free(p);
}

/* the frames of one block */
static void block_in(const unsigned char* b, unsigned n)
{
    unsigned ndp = get16le(b + 10), hops = 0;
    while (ndp && hops++ < 16) {
        unsigned len, next, e;
        if (ndp + 12 > n || (get32le(b + ndp) & 0x00ffffffu) != (NDP16 & 0x00ffffffu))
            return;
        len = get16le(b + ndp + 4);
        next = get16le(b + ndp + 6);
        for (e = ndp + 8; e + 4 <= ndp + len && e + 4 <= n; e += 4) {
            const unsigned at = get16le(b + e), dl = get16le(b + e + 2);
            if (!at || !dl)
                break;
            if (at + dl <= n)
                frame_in(b + at, dl);
        }
        ndp = next;
    }
}

/* bytes from the bulk IN pipe (one or more blocks, maybe a pad byte after one of a multiple of 512 bytes) */
void ncm_input(const unsigned char* data, unsigned n)
{
    if (n > sizeof(g_rx) - g_rxn) {
        say("ncm: receive buffer overflow, %u bytes dropped", g_rxn);
        g_rxn = 0;
        if (n > sizeof(g_rx))
            return;
    }
    memcpy(g_rx + g_rxn, data, n);
    g_rxn += n;
    for (;;) {
        unsigned len, used;
        if (g_rxn < 12)
            return;
        if (get32le(g_rx) != NTH16) {   /* not at a block: on to the next "NCMH" */
            unsigned i;
            for (i = 1; i + 4 <= g_rxn && get32le(g_rx + i) != NTH16; ++i) {
            }
            if (i > 1 || g_rx[0])
                say("ncm: %u bytes outside a block skipped", i);
            memmove(g_rx, g_rx + i, g_rxn - i);
            g_rxn -= i;
            continue;
        }
        len = get16le(g_rx + 8);
        if (len < 12 || len > sizeof(g_rx)) {
            say("ncm: block length %u: buffer reset", len);
            g_rxn = 0;
            return;
        }
        if (g_rxn < len)
            return;
        block_in(g_rx, len);
        used = len;
        if (len % 512 == 0 && g_rxn > len && g_rx[len] == 0)
            used = len + 1;   /* the short-packet pad byte */
        memmove(g_rx, g_rx + used, g_rxn - used);
        g_rxn -= used;
    }
}

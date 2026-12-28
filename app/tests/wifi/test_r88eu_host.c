/* the RTL8188EUS driver (rtwn/rtwn_r88eu.c) against a chip of its own: the registers answer as FreeBSD's driver waits for them,
 * the ROM is read bit by bit, the firmware lands in a memory that is compared, beacons and frames are taken apart as the
 * chip does; then received frames, also in two parts, and Tx reports go back. PC only:
 *   tests/test_carplay_host.sh wifi */
#include <errno.h>
#include <stdarg.h>
#include "rtwn/rtwn_r88eu.c"

static int bad, checks;
static void ok(const char* what, int c) { ++checks; bad += !c; printf("%s %s\n", c ? "ok  " : "FAIL", what); }

/* ---- the chip ---- */
static uint8_t R[0x10000], FWMEM[8 * 4096], ROM[512], EF[256];
static uint32_t RF[256];
static uint8_t LLT[256];
static unsigned nreg, fwbytes, ncmd, nbeacon, ntx, npower_off;
static int fw_ok_len, gone_at = -1, temp = 0x18, no_beacon_valid, cut, iq_fail;
static uint8_t* fwimg;
static uint8_t last[4096];
static int last_n, last_pipe;
static int off_order[64], noff;
static uint32_t g4(unsigned a) { return le32dec(R + a); }
static void p4(unsigned a, uint32_t v) { memcpy(R + a, &v, 4); }

static void chip_reset(void)
{
    memset(R, 0, sizeof(R)); memset(FWMEM, 0, sizeof(FWMEM)); memset(RF, 0, sizeof(RF)); memset(LLT, 0, sizeof(LLT));
    p4(0x04, 0x00020000);
    nreg = fwbytes = ncmd = nbeacon = ntx = npower_off = 0; gone_at = -1; no_beacon_valid = 0;
}
int wusb_reg(struct wusb* u, int in, unsigned a, void* buf, unsigned n)
{
    uint8_t* b = (uint8_t*)buf;
    ++nreg;
    if (gone_at >= 0 && (int)nreg > gone_at) return ENXIO;
    if (a + n > sizeof(R)) { printf("FAIL register %x+%u\n", a, n); ++bad; return EIO; }
    if (in) {
        if (a <= 0x80 && a + n > 0x80 && a == 0x80) {
            uint32_t v = g4(0x80);
            const int same = fw_ok_len && !memcmp(FWMEM, fwimg + 32, fw_ok_len);
            if (same) v |= R92C_MCUFWDL_CHKSUM_RPT;
            p4(0x80, v);
        }
        memcpy(b, R + a, n);
        return 0;
    }
    if (a >= 0x1000 && a < 0x2000) {   /* the firmware's window: page in MCUFWDL */
        const unsigned page = (g4(0x80) >> 16) & 7;
        if (!(R[0x80] & R92C_MCUFWDL_EN)) { printf("FAIL firmware without download enable\n"); ++bad; }
        memcpy(FWMEM + page * 4096 + (a - 0x1000), b, n); fwbytes += n;
        return 0;
    }
    if (a == 0x02 && n == 2) {   /* the 8051 starts with the firmware marked ready */
        const int was = R[0x03] & 4, now = b[1] & 4;
        memcpy(R + a, b, n);
        if (!was && now && (R[0x80] & R92C_MCUFWDL_RDY)) R[0x80] |= R92C_MCUFWDL_WINTINI_RDY;
        return 0;
    }
    if (a == 0x824 && n == 4 && (b[3] & 0x80) && !(R[0x827] & 0x80)) {   /* the RF register is read at the rising edge */
        const uint32_t v = RF[(le32dec(b) >> 23) & 255]; p4(0x8a0, v); p4(0x8b8, v); }
    memcpy(R + a, b, n);
    if (a == 0x80) R[0x80] &= ~R92C_MCUFWDL_CHKSUM_RPT;   /* written: cleared; set again by the next reading if the memory is right */
    if (a == 0x05) { if (R[0x05] & 2) ++npower_off; R[0x05] &= ~3; }                     /* APFM_ONMAC, APFM_OFF: done */
    if (a == 0x1e0 && (g4(0x1e0) >> 30) == 1) { const uint32_t v = g4(0x1e0); LLT[(v >> 8) & 255] = (uint8_t)v; p4(0x1e0, v & 0x3fffffff); }
    if (a == 0x30 && n == 4 && !(b[3] & 0x80)) { const uint32_t v = g4(0x30); p4(0x30, (v & ~0xffu) | EF[(v >> 8) & 255] | 0x80000000u); }
    if (a >= 0x1d0 && a < 0x1e0) ++ncmd;
    if (a == 0x840 && n == 4) { const uint32_t v = g4(0x840); RF[(v >> 20) & 255] = v & 0xfffff; if (((v >> 20) & 255) == 0x42) RF[0x42] = (uint32_t)temp << 10; }
    if (a == 0xe48 && iq_fail) p4(0xeac, 1u << 28);
    return 0;
}
static uint16_t xorsum(const uint8_t* b) { uint16_t s = 0; int i; for (i = 0; i < 16; ++i) s ^= le16dec(b + 2 * i); return s; }
int wusb_out(struct wusb* u, unsigned i, const void* buf, unsigned n, unsigned ms)
{
    const uint8_t* b = (const uint8_t*)buf;
    if (gone_at >= 0) return ENXIO;
    memcpy(last, b, n); last_n = (int)n; last_pipe = (int)i;
    if (n % 512 == 0) { printf("FAIL a transfer of whole packets (%u)\n", n); ++bad; }
    if (xorsum(b)) { printf("FAIL checksum\n"); ++bad; }
    if ((int)le16dec(b) != (int)n - 32 - (int)((le32dec(b + 4) >> 26) & 31) * 8 || b[2] != 32) { printf("FAIL lengths\n"); ++bad; }
    if (((le32dec(b + 4) >> 8) & 31) == 0x10) { ++nbeacon; if (!no_beacon_valid) R[0x20a] |= 1; } else ++ntx;
    return 0;
}
static uint8_t in[65536]; static int in_n;
int wusb_in(struct wusb* u, void* buf, unsigned n, unsigned ms) { const int k = in_n; if (k > (int)n) { printf("FAIL read size\n"); ++bad; } memcpy(buf, in, k); in_n = 0; return k; }
static unsigned nouts = 2;
unsigned wusb_nout(const struct wusb* u) { return nouts; }
void wusb_spin_us(unsigned us) {}
void rtwn_delay(struct rtwn_softc* sc, int us) {}
static char text[8192];
void rtwn_log(const char* f, ...) { va_list a; char b[400]; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); printf("     log: %s%s", b, b[strlen(b) - 1] == '\n' ? "" : "\n"); if (strlen(text) + strlen(b) < sizeof text) strcat(text, b); }
/* nbt_wifi.c's hooks */
int rtwn_usb_write_region_1(struct rtwn_softc* sc, uint16_t a, uint8_t* b, int n) { const int rc = wusb_reg((struct wusb*)sc->usb, 0, a, b, (unsigned)n); if (rc == ENXIO) sc->gone = 1; return rc; }
int rtwn_usb_read_region_1(struct rtwn_softc* sc, uint16_t a, uint8_t* b, int n) { const int rc = wusb_reg((struct wusb*)sc->usb, 1, a, b, (unsigned)n); if (rc == ENXIO) sc->gone = 1; return rc; }

static void rom_make(void)
{
    struct r88e_rom* r = (struct r88e_rom*)ROM;
    static const uint8_t mac[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
    int i, k, at = 0;
    memset(ROM, 0xff, sizeof ROM); memset(EF, 0xff, sizeof EF);
    for (i = 0; i < 6; ++i) r->cck_tx_pwr[i] = (uint8_t)(0x28 + i);
    for (i = 0; i < 5; ++i) r->ht40_tx_pwr[i] = (uint8_t)(0x26 + i);
    r->tx_pwr_diff = 0x2e; r->crystalcap = 0x1f; r->thermal_meter = 0x18; r->rf_board_opt = 0x01;
    memcpy(r->diff_d0.usb.macaddr, mac, 6);
    for (i = 0; i < 64; ++i) {   /* 8-byte blocks, words that are all ff left out; block 15 and up with the long header */
        int msk = 0;
        for (k = 0; k < 4; ++k) if (ROM[i * 8 + k * 2] == 0xff && ROM[i * 8 + k * 2 + 1] == 0xff) msk |= 1 << k;
        if (msk == 15) continue;
        if (i < 15) EF[at++] = (uint8_t)(i << 4 | msk);
        else { EF[at++] = (uint8_t)((i & 7) << 5 | 0x0f); EF[at++] = (uint8_t)((i >> 3) << 4 | msk); }
        for (k = 0; k < 4; ++k) if (!(msk & 1 << k)) { EF[at++] = ROM[i * 8 + k * 2]; EF[at++] = ROM[i * 8 + k * 2 + 1]; }
    }
}
static unsigned got_n, got_total; static uint8_t got[4096]; static int got_fail;
static void on_frame(const unsigned char* f, unsigned n)
{   /* every test frame: f[24] a number, then a pattern */
    unsigned i; ++got_n; got_total += n;
    for (i = 25; i < n; ++i) if (f[i] != (uint8_t)(f[24] * 7 + i)) { got_fail = 1; break; }
    memcpy(got, f, n < sizeof got ? n : sizeof got);
}
static int put_rx(uint8_t* p, int num, int len, uint32_t flags)   /* len: header and body, without FCS */
{
    int i; const int info = 32;
    memset(p, 0, 24 + info + len + 4);
    p4(0, 0);
    { const uint32_t d0 = (uint32_t)(len + 4) | (info / 8) << 16 | 1u << 26 | flags; const uint32_t d3 = 0x40 | 15; memcpy(p, &d0, 4); memcpy(p + 12, &d3, 4); }
    p[24 + 4] = (110 - 48) << 1;
    p[24 + info] = 0x88; p[24 + info + 24] = (uint8_t)num;
    for (i = 25; i < len; ++i) p[24 + info + i] = (uint8_t)(num * 7 + i);
    return 24 + info + len + 4;
}
static void feed(const uint8_t* b, int n) { memcpy(in, b, n); in_n = n; r88eu_drv.rx(on_frame); }
static void report(int macid, int good, int retries)
{
    uint8_t b[32]; const uint32_t d0 = 8, d3 = 1u << 14;
    memset(b, 0, sizeof b); memcpy(b, &d0, 4); memcpy(b + 12, &d3, 4);
    b[24] = 0x80; b[25] = (uint8_t)(macid | (good ? 0x40 : 0)); b[26] = (uint8_t)(retries | (good ? 0 : 0x80)); feed(b, 32);
}
static unsigned rate_of(void) { return le32dec(last + 20) & 0x3f; }

int main(int argc, char** argv)
{
    struct wifi_fw fw; unsigned char mac[6]; struct ap_sta sta; FILE* f = fopen(argv[1], "rb"); uint8_t frame[2000]; int i, rc, full;
    static uint8_t buf[40000];
    fwimg = malloc(20000); fw.size = (unsigned)fread(fwimg, 1, 20000, f); fclose(f); fw.data = fwimg; fw.name = "x"; fw_ok_len = (int)fw.size - 32;
    rom_make(); chip_reset(); temp88.next = 0;

    rc = r88eu_drv.start((struct wusb*)1, 14, &fw, 1, 6, "DE", mac);
    full = (int)nreg;
    printf("     start: %u register accesses\n", nreg);
    ok("the start", !rc);
    ok("the MAC address from the ROM", !memcmp(mac, "\x02\x11\x22\x33\x44\x55", 6));
    ok("the firmware arrived whole, once", fwbytes == fw.size - 32 && !memcmp(FWMEM, fw.data + 32, fw.size - 32));
    ok("the firmware runs, download off", (R[0x80] & 0x43) == 0x42);
    ok("page list: 0..168 on, 169 the end, 170..176 a ring", LLT[0] == 1 && LLT[168] == 169 && LLT[169] == 0xff && LLT[170] == 171 && LLT[175] == 176 && LLT[176] == 170);
    ok("pages: 142 public, 14 high, 13 normal", R[0x202] == 142 && R[0x200] == 14 && R[0x214] == 13);
    ok("boundaries", R[0x424] == 170 && R[0x425] == 170 && R[0x45d] == 170 && R[0x114] == 170 && R[0x209] == 170 && le16dec(R + 0x116) == 0x23ff);
    ok("page size 128", R[0x104] == 0x11);
    ok("two pipes: high and normal queue", (le16dec(R + 0x10c) & 0xfff0) == 0xfaf0 && (R[0x10c] & 4));
    ok("access point, our address", (R[0x102] & 3) == 3 && !memcmp(R + 0x610, mac, 6) && !memcmp(R + 0x618, mac, 6));
    ok("beacon interval 100", le16dec(R + 0x554) == 100);
    ok("channel 6, 20 MHz", (RF[0x18] & 0x3ff) == 6 && (RF[0x18] & 0xc00) == 0xc00);
    ok("power of channel 6 (OFDM 28-2, HT 28+2, CCK 2a)", R[0xe00] == 0x26 && R[0xe10] == 0x2a && R[0xe09] == 0x2a);
    ok("answers in CCK and OFDM 6/12/24", (g4(0x440) & 0xfffff) == 0x15f);
    ok("receiving and sending on", (R[0x100] & 0xc0) == 0xc0 && R[0x522] == 0);
    ok("the filter passes our network's frames", (g4(0x608) & (R92C_RCR_APM | R92C_RCR_AM | R92C_RCR_AB | R92C_RCR_APPFCS)) == (R92C_RCR_APM | R92C_RCR_AM | R92C_RCR_AB | R92C_RCR_APPFCS) && !(g4(0x608) & (R92C_RCR_AAP | R92C_RCR_CBSSID_DATA)) && le16dec(R + 0x6a4) == 0xffff);
    ok("Tx reports on", R[0x4ec] == 1);
    ok("only stations 0 and 1 may be sent to", g4(0x484) == ~3u);
    ok("no beacons yet", !(R[0x550] & 8));

    memset(frame, 0x5a, sizeof frame); frame[0] = 0x80; frame[1] = 0; memset(frame + 4, 0xff, 6);
    ok("a beacon", !r88eu_drv.beacon(frame, 230) && nbeacon == 1 && last_pipe == 0 && !memcmp(last + 32, frame, 230));
    ok("its descriptor: beacon queue, group, CCK 1", last[3] == 0x8d && ((le32dec(last + 4) >> 8) & 31) == 0x10 && rate_of() == 0 && (le32dec(last + 16) & 0x100));
    ok("beacons on", (R[0x550] & 8) && (R[0x542] & 0x08 || R[0x552] & 0x08));
    ok("one of 480 bytes: moved by 8", !r88eu_drv.beacon(frame, 480) && last_n == 520 && !memcmp(last + 40, frame, 480));
    no_beacon_valid = 1; ok("a beacon the chip does not take: an error after five", r88eu_drv.beacon(frame, 230) && nbeacon == 7); no_beacon_valid = 0;

    /* a probe response, before anyone joined */
    frame[0] = 0x50; frame[4] = 0x02; r88eu_drv.tx(frame, 200);
    ok("management: its queue, macid 1, OFDM 6, chip's numbers", ((le32dec(last + 4) >> 8) & 31) == 0x12 && (last[4] & 63) == 1 && rate_of() == 4 && (last[15] & 0x80) && last_pipe == 0);
    memset(&sta, 0, sizeof sta); sta.ht = sta.qos = sta.sgi20 = 1; r88eu_drv.sta(&sta, 1);
    ok("the station's macid 2 opened", g4(0x484) == ~7u && ncmd == 2);
    frame[0] = 0x88; frame[1] = 2; frame[22] = 0x50; frame[23] = 0x12; r88eu_drv.tx(frame, 150);
    ok("EAPOL: OFDM 6, no report", rate_of() == 4 && !(le32dec(last + 8) & 0x80000) && (last[4] & 63) == 2 && last_pipe == 1);
    frame[1] = 0x42; r88eu_drv.tx(frame, 1500);
    ok("data: MCS 4, short GI, report, our number, no aggregate", rate_of() == 16 && (last[20] & 0x40) && (le32dec(last + 8) & 0x90000) == 0x90000 && le16dec(last + 14) == 0x125 && ((le32dec(last + 4) >> 8) & 31) == 0 && !memcmp(last + 32, frame, 1500));
    for (i = 24; i < 1700; ++i) if (r88eu_drv.tx(frame, i)) break;
    ok("every length 24..1699 goes out", i == 1700);
    memset(frame + 4, 0xff, 6); r88eu_drv.tx(frame, 300); ok("group data: macid 1, OFDM 6, no retries", (last[3] & 1) && (last[4] & 63) == 1 && rate_of() == 4 && !(le32dec(last + 20) & 0x20000)); frame[4] = 2;

    /* the rate */
    for (i = 0; i < 24 * 3; ++i) report(2, 1, 0); r88eu_drv.tx(frame, 100); ok("all at the first try: up to MCS 7", rate_of() == 19);
    for (i = 0; i < 200; ++i) report(2, 1, 0); r88eu_drv.tx(frame, 100); ok("and no further", rate_of() == 19);
    for (i = 0; i < 24; ++i) report(2, 1, 2); r88eu_drv.tx(frame, 100); ok("repeats: down one", rate_of() == 18);
    for (i = 0; i < 3; ++i) report(2, 0, 12); r88eu_drv.tx(frame, 100); ok("three lost: down at once", rate_of() == 17);
    for (i = 0; i < 100; ++i) report(1, 0, 12); r88eu_drv.tx(frame, 100); ok("another macid's reports do not count", rate_of() == 17);
    for (i = 0; i < 100; ++i) report(2, 0, 12); r88eu_drv.tx(frame, 100); ok("all lost: MCS 0, no lower", rate_of() == 12);
    { int tried = 0, n, most = 0;   /* MCS 0..5 are good, 6 is not */
      rate_reset(1, 1, 1);
      for (n = 0; n < 24 * 200; ++n) { int s; const int m = rate_now(&s) - 12; if (m > most) most = m; tried += m >= 6; report(2, 1, m >= 6 ? 3 : 0); }
      printf("     MCS 6 bad: used for %d of %d frames, highest %d\n", tried, n, most); ok("a rate that is too high is tried ever less", tried > 0 && tried * 20 < n && most == 6); }
    sta.ht = 0; r88eu_drv.sta(&sta, 1); r88eu_drv.tx(frame, 100); ok("a station without 11n: OFDM 24, 11bg", rate_of() == 8 && !(last[20] & 0x40) && ((le32dec(last + 4) >> 16) & 15) == 4);
    sta.ht = 1; r88eu_drv.sta(&sta, 1);

    /* received */
    { int at = 0, k, total = 0, sizes[12];
      for (k = 0; k < 12; ++k) { const int len = 30 + (k * 547) % 1560; int n = put_rx(buf + at, k + 1, len, 0); total += len; sizes[k] = at; at += roundup2(n, 128); if (k == 11) at -= roundup2(n, 128) - n; }
      got_n = got_total = 0; feed(buf, at); ok("twelve frames in one transfer", got_n == 12 && !got_fail && (int)got_total == total);
      /* the same, cut in two at every place */
      { int c, wrong = 0;
        for (c = 1; c < at; ++c) {
            static uint8_t two[40000];
            got_n = got_total = 0; got_fail = 0; rx_have = 0;
            feed(buf, c);
            /* the chip begins the next transfer with the rest; what follows is aligned from that transfer's begin */
            { int k2, out, rest; for (k2 = 11; k2 >= 0 && sizes[k2] >= c; --k2) ;
              { const int e = sizes[k2] + 24 + (int)((le32dec(buf + sizes[k2]) >> 16) & 15) * 8 + (int)(le32dec(buf + sizes[k2]) & 0x3fff);
                if (c >= e) { rest = 0; out = 0; } else { rest = e - c; memcpy(two, buf + c, rest); out = k2 < 11 ? roundup2(rest, 128) : rest; }
                for (++k2; k2 < 12; ++k2) { const int e2 = 24 + (int)((le32dec(buf + sizes[k2]) >> 16) & 15) * 8 + (int)(le32dec(buf + sizes[k2]) & 0x3fff); memcpy(two + out, buf + sizes[k2], e2); out += k2 < 11 ? roundup2(e2, 128) : e2; } }
              if (out) feed(two, out); }
            if (got_n != 12 || got_fail || (int)got_total != total) { if (!wrong++) printf("     cut at %d: %u frames, %u bytes of %d\n", c, got_n, got_total, total); }
        }
        ok("cut in two anywhere: still all twelve", !wrong); }
      { unsigned s = 1; int t; for (t = 0; t < 300000; ++t) { int n; s = s * 1103515245u + 12345u; n = (int)(s >> 8) % 400 + 1; for (k = 0; k < n; ++k) { s = s * 1103515245u + 12345u; buf[k] = (uint8_t)(s >> 16); } feed(buf, n); } ok("300000 transfers of noise: nothing breaks", 1); rx_have = 0; }
      got_n = 0; got_fail = 0; k = put_rx(buf, 1, 200, 1u << 14); feed(buf, k); ok("a frame with a bad checksum is dropped", !got_n);
      k = put_rx(buf, 1, 200, 0); feed(buf, k); ok("then a good one passes", got_n == 1); ok("its signal", rx88.rssi == -48); }

    /* the temperature */
    temp88.next = temp88.last = 0; temp88.measured = 0; temp88.at = 0; text[0] = 0; temp = 0x18;
    { long long t; for (t = 1000; t < 60000; t += 500) temp_calib(&sc88, t); ok("the same temperature: nothing", !text[0] && temp88.at == 0x18);
      temp = 0x1b; for (; t < 90000; t += 500) temp_calib(&sc88, t); ok("three more: nothing", !text[0]);
      R[0x550] |= 8; temp = 0x1d; for (; t < 120000; t += 500) temp_calib(&sc88, t); ok("five more: calibrated once, beacons on again after it", strstr(text, "24 -> 29") && !strstr(strstr(text, "24 -> 29") + 8, "->") && (R[0x550] & 8) && !R[0x522]); }

    r88eu_drv.sta(&sta, 0); ok("the station left: its macid closed", g4(0x484) == ~3u);
    r88eu_drv.stop(); ok("the stop: chip off, firmware stopped", npower_off == 1 && !R[0x80] && !R[0x1f]);
    r88eu_drv.stop(); ok("a second stop does nothing", npower_off == 1);
    ok("after it nothing is sent", r88eu_drv.tx(frame, 100) && r88eu_drv.beacon(frame, 100));
    chip_reset(); ok("started again", !r88eu_drv.start((struct wusb*)1, 14, &fw, 1, 1, "DE", mac) && (RF[0x18] & 0x3ff) == 1);
    /* the program died: the chip still runs */
    R[0x100] = 0xff; npower_off = 0; memset(FWMEM, 0, sizeof FWMEM);
    ok("a chip still running is switched off, then starts", !r88eu_drv.start((struct wusb*)1, 14, &fw, 1, 1, "DE", mac) && npower_off == 1 && !memcmp(FWMEM, fw.data + 32, fw.size - 32)); r88eu_drv.stop();
    ok("channel 36: refused", r88eu_drv.start((struct wusb*)1, 14, &fw, 1, 36, "DE", mac)); r88eu_drv.stop();
    { int k, wrong = 0; for (k = 0; k < full; k += 37) { chip_reset(); gone_at = k; if (!r88eu_drv.start((struct wusb*)1, 14, &fw, 1, 6, "DE", mac)) ++wrong; r88eu_drv.stop(); } ok("pulled out at any moment of the start: an error, no hang", !wrong); }
    nouts = 3; chip_reset(); r88eu_drv.start((struct wusb*)1, 14, &fw, 1, 6, "DE", mac); r88eu_drv.sta(&sta, 1); r88eu_drv.tx(frame, 100); ok("three pipes: data on the third", last_pipe == 2); r88eu_drv.stop();
    { struct wifi_fw w = fw; uint8_t* c = malloc(fw.size); memcpy(c, fw.data, fw.size); c[5000] ^= 1; w.data = c; chip_reset(); ok("damaged firmware: refused by the chip", r88eu_drv.start((struct wusb*)1, 14, &w, 1, 6, "DE", mac)); r88eu_drv.stop(); }
    printf("%d checks, %d failed\n", checks, bad);
    return bad != 0;
}

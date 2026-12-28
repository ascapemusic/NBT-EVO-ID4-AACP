/* nbt_carplay host test: the iPhone's calls for the cluster (cp_phone.h) over a pretend iAP2 link: named in the identification
 * only when wanted, taken out again when the iPhone refuses them, the lists, the call, the signal, the commands. By cable, and
 * with WIRELESS over Bluetooth. Names and numbers in here are made up; none may reach the log.
 * SPDX-License-Identifier: GPL-3.0-only
 * Built by tests/test_carplay_host.sh, with CP_RAM a folder of its own. */
#define main gps_main
#include "test_car_gps_host.c"
#undef main

static const char* text(const char* path)
{
    static char b[4000];
    const int n = file_read(path, b, sizeof(b) - 1);
    b[n < 0 ? 0 : n] = 0;
    return n < 0 ? "(none)" : b;
}
static unsigned entry(unsigned char* b, unsigned at, unsigned list, unsigned index, const char* number, const char* name, int type)
{
    unsigned char g[300];
    unsigned gn = prm_u16(g, 0, 0, index);
    if (number) gn = prm_str(g, gn, 1, number);
    if (name) gn = prm_str(g, gn, 2, name);
    if (type) gn = prm_u8(g, gn, 6, (unsigned)type);
    return prm(b, at, list, g, gn);
}
static unsigned call(unsigned char* b, int st, int dir, const char* number, const char* name, const char* uuid)
{
    unsigned at = prm_u8(b, 0, 2, (unsigned)st);
    if (dir) at = prm_u8(b, at, 3, (unsigned)dir);
    if (number) at = prm_str(b, at, 0, number);
    if (name) at = prm_str(b, at, 1, name);
    if (uuid) at = prm_str(b, at, 4, uuid);
    return at;
}
static void begin(void)
{
    static struct iap2_carplay cp;
    g_outn = 0;
    memset(&L, 0, sizeof(L));
    phone_over();
    iap2_call = 0;
#ifdef WIRELESS
    cp.wireless = 1;
    cp.ssid = "x"; cp.passphrase = "y";
#endif
    L.cp = &cp;
    L.peer_window = 1;
}
int main(void)
{
    unsigned char b[4000];
    static const unsigned char refuse[] = {0, 6, 0, 6, 0x41, 0x70}, all[] = {0, 4, 0, 6}, other[] = {0, 6, 0, 6, 0x41, 0x54};
    unsigned n = 0, at, i;
    setenv("NBT_CAR_GPS", "0", 1);
    begin();
    MSG(0x1d00, b, 0);
    ok("off: not named", !has(0x1d01, 6, 0x4170) && !has(0x1d01, 7, 0x4171) && has(0x1d01, 6, 0x4154));
    at = call(b, 2, 1, "0123", "Somebody", "u1");
    MSG(0x4155, b, at);
    ok("off: the call goes nowhere", iap2_call == 2 && !strcmp(text(PHONE_CALL), "(none)"));
    start_control(); acked();
    ok("off: no lists asked for", !last(0x4170, 1, &n));

    setenv("NBT_CALLS", "1", 1);
    begin();
    MSG(0x1d00, b, 0);
    ok("on: named", has(0x1d01, 6, 0x4170) && has(0x1d01, 6, 0x415a) && has(0x1d01, 6, 0x415c) && has(0x1d01, 7, 0x4171) && has(0x1d01, 6, 0x4154));
    MSG(0x1d03, refuse, sizeof(refuse));
    ok("refused: again without them", !has(0x1d01, 6, 0x4170) && !has(0x1d01, 7, 0x4171) && has(0x1d01, 6, 0x4154) && !L.failed);
    start_control(); acked();
    ok("refused: no lists asked for", !last(0x4170, 1, &n));
    begin();
    MSG(0x1d00, b, 0);
    MSG(0x1d03, all, sizeof(all));
    ok("refused as a whole: again without them", !has(0x1d01, 6, 0x4170) && has(0x1d01, 6, 0x4154) && !L.failed);
    begin();
    MSG(0x1d00, b, 0);
    MSG(0x1d03, other, sizeof(other));
    ok("something else refused: the calls stay", !g_phone.basic);

    begin();
    MSG(0x1d00, b, 0);
    MSG(0x1d02, b, 0);
    start_control(); acked();
    ok("the lists are asked for", last(0x4170, 1, &n) && n == 40 && last(0x4170, 6, &n) && n == 24);
    g_outn = 0;
    g_clk += 9000; phone_step(); acked();
    ok("not again at once", !last(0x4170, 1, &n));
    g_clk += 1500; phone_step(); acked();
    ok("again after 10 s", last(0x4170, 1, &n) != 0);
    g_outn = 0;
    g_clk += 20000; phone_step(); acked();
    ok("only once", !last(0x4170, 1, &n));

    at = prm_u8(b, 0, 0, 1);
    at = entry(b, at, 1, 0, "+48 123", "Anna\tB", 1);
    at = entry(b, at, 1, 1, "0456", 0, 3);
    at = prm_u16(b, at, 2, 2);
    MSG(0x4171, b, at);
    ok("recent calls", !strcmp(text(PHONE_RECENTS), "i\t+48 123\tAnna B\nm\t0456\t\n"));
    at = entry(b, 0, 1, 1, "0789", "C", 2);
    MSG(0x4171, b, at);
    ok("one of them new", !strcmp(text(PHONE_RECENTS), "i\t+48 123\tAnna B\no\t0789\tC\n"));
    at = entry(b, 0, 6, 0, "0111", "Fav", 0);
    MSG(0x4171, b, at);
    ok("favourites", !strcmp(text(PHONE_FAVOURITES), "f\t0111\tFav\n"));
    for (at = 0, i = 0; i < 25; ++i)
        at = entry(b, at, 1, i, "0123456789", "A name", 1);
    MSG(0x4171, b, at);
    for (n = 0, i = 0; text(PHONE_RECENTS)[i]; ++i)
        n += text(PHONE_RECENTS)[i] == '\n';
    ok("12 rows at most", n == 12);
    at = entry(b, 0, 1, 60000, "1", "x", 1);
    b[at] = 0; b[at + 1] = 200; b[at + 2] = 0; b[at + 3] = 1;   /* longer than the message */
    MSG(0x4171, b, at + 4);
    ok("nonsense is left out", g_phone.rec.n == 25);

    at = prm_u8(b, 0, 0, 3);
    MSG(0x4158, b, at);
    ok("signal", !strcmp(text(PHONE_SIGNAL), "3\n"));

    file_write(PHONE_CMD, "end\n", 4);
    g_outn = 0; phone_step(); acked();
    ok("no call: nothing ended, the command is gone", !last(0x415c, 0, &n) && access(PHONE_CMD, F_OK));
    at = call(b, 2, 1, "0123", "Somebody", "u1");
    MSG(0x4155, b, at);
    ok("a call comes", !strcmp(text(PHONE_CALL), "2 1\n0123\nSomebody\n"));
    at = call(b, 4, 1, 0, 0, "u1");
    MSG(0x4155, b, at);
    ok("answered: still named", !strcmp(text(PHONE_CALL), "4 1\n0123\nSomebody\n"));
    file_write(PHONE_CMD, "end\n", 4);
    phone_step(); acked();
    ok("ended", last(0x415c, 1, &n) && n == 3 && !memcmp(last(0x415c, 1, &n), "u1", 3) && last(0x415c, 0, &n) && last(0x415c, 0, &n)[0] == 0);
    at = call(b, 4, 1, 0, 0, "u2");
    MSG(0x4155, b, at);
    ok("another call: not the old name", !strcmp(text(PHONE_CALL), "4 1\n\n\n"));
    at = call(b, 0, 0, 0, 0, "u2");
    MSG(0x4155, b, at);
    ok("over", !strncmp(text(PHONE_CALL), "0 0\n", 4) && !iap2_call);

    file_write(PHONE_CMD, "dial +48", 8);
    g_outn = 0; phone_step(); acked();
    ok("half a command waits", !last(0x415a, 1, &n) && !access(PHONE_CMD, F_OK));
    file_write(PHONE_CMD, "dial +48 123\n", 13);
    phone_step(); acked();
    ok("dialled", last(0x415a, 1, &n) && !strcmp((const char*)last(0x415a, 1, &n), "+48 123") && last(0x415a, 2, &n)[0] == 1 && access(PHONE_CMD, F_OK));
    file_write(PHONE_CMD, "dial 1;rm x\n", 12);
    g_outn = 0; phone_step(); acked();
    ok("letters are no number", !last(0x415a, 1, &n) && access(PHONE_CMD, F_OK));
    {   /* a name cut in the middle of a letter */
        char o[8];
        phone_text(o, 6, (const unsigned char*)"ab\xc3\xb3\xc5\x82z", 7);
        ok("whole letters only", !strcmp(o, "ab\xc3\xb3"));
    }
    phone_over();
    ok("at the end nothing stays", access(PHONE_CALL, F_OK) && access(PHONE_RECENTS, F_OK) && access(PHONE_FAVOURITES, F_OK) && access(PHONE_SIGNAL, F_OK));
    printf(g_bad ? "FAILED (%d)\n" : "calls for the cluster OK\n", g_bad);
    return g_bad != 0;
}

/* nbt_carplay: the iPhone's telephone for the instrument cluster: who calls, the recent calls and the favourites, the signal
 * strength, and "call that number" / "end the call" the other way. A part of cp_iap2.c, included there only.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * Only with NBT_CALLS=1 (Settings, "Calls in
 * cluster"): otherwise nothing of this is asked of the iPhone and no name or number leaves this program.
 * RAM files for nbt-aad (src/car/car_calls.hpp), readable by root only:
 *   CP_RAM "tel-call"        "status direction" (as CallStateUpdate), number, name
 *   CP_RAM "tel-signal"      0..5
 *   CP_RAM "tel-recents"     one line per call: type (i incoming, o outgoing, m missed, ? not known) TAB number TAB name
 *   CP_RAM "tel-favourites"  "f" TAB number TAB name
 * and from it: CP_RAM "tel-cmd", one line: "dial <number>" or "end".
 * Neither names nor numbers go into the log. */
#ifndef NBT_CARPLAY_PHONE_H
#define NBT_CARPLAY_PHONE_H

/* StartListUpdates, StopListUpdates, InitiateCall, EndCall; ListUpdate. Should the iPhone refuse the identification with
 * them, it is sent again without them (g_phone.basic) and CarPlay starts as before. */
static const unsigned short PHONE_SENT[] = {0x4170, 0x4172, 0x415a, 0x415c};
#define PHONE_TAKEN 0x4171
#define PHONE_CALL CP_RAM "tel-call"
#define PHONE_SIGNAL CP_RAM "tel-signal"
#define PHONE_RECENTS CP_RAM "tel-recents"
#define PHONE_FAVOURITES CP_RAM "tel-favourites"
#define PHONE_CMD CP_RAM "tel-cmd"

enum { LIST_MAX = 30, LIST_ROWS = 12, LIST_FILE = 2000 };   /* 2000: ram_write writes that much in one go */
struct list_entry {
    char number[64], name[96];
    int type;
};
struct phone_list {
    struct list_entry e[LIST_MAX];
    unsigned n;
    int logged;
};
static struct {
    int basic, offered;            /* refused by this iPhone; named in the last identification */
    int seen;                      /* a ListUpdate came */
    long long again_at;            /* StartListUpdates once more then (0: done) */
    char number[64], name[96];     /* the call */
    unsigned char uuid[64];
    unsigned uuid_n;
    int signal;
    struct phone_list rec, fav;
} g_phone;

static int phone_wanted(void)
{
    const char* e = getenv("NBT_CALLS");
    return e && !strcmp(e, "1");
}

/* each identification: our messages behind the others */
static void phone_names(unsigned short* s, unsigned* sn, unsigned short* t, unsigned* tn)
{
    unsigned i;
    g_phone.offered = phone_wanted() && !g_phone.basic;
    if (!g_phone.offered)
        return;
    for (i = 0; i < sizeof(PHONE_SENT) / sizeof(PHONE_SENT[0]); ++i)
        s[(*sn)++] = PHONE_SENT[i];
    t[(*tn)++] = PHONE_TAKEN;
}

/* the iPhone rejected the identification (p, n: what it refused): once more without them? Only if they are among it, or it does
 * not say; anything else is identify_again()'s */
static int phone_refused(const unsigned char* p, unsigned n)
{
    unsigned a = 0, i, k;
    int ours = 0, vague = 1;
    if (!g_phone.offered)
        return 0;
    while (a + 4 <= n) {
        const unsigned pl = get16(p + a), id = get16(p + a + 2);
        if (pl < 4 || a + pl > n)
            break;
        if (!a)
            vague = 0;
        if (id == 6 || id == 7) {
            if (pl < 6)
                vague = 1;   /* a list as a whole */
            for (i = 4; i + 2 <= pl; i += 2) {
                ours |= get16(p + a + i) == PHONE_TAKEN;
                for (k = 0; k < sizeof(PHONE_SENT) / sizeof(PHONE_SENT[0]); ++k)
                    ours |= get16(p + a + i) == PHONE_SENT[k];
            }
        }
        a += pl;
    }
    if (!ours && !vague)
        return 0;
    g_phone.basic = 1;
    return 1;
}

static void phone_text(char* out, unsigned size, const unsigned char* v, unsigned n)
{
    unsigned i, k = 0;
    for (i = 0; v && i < n && v[i] && k + 1 < size; ++i)
        out[k++] = v[i] < 32 ? ' ' : (char)v[i];
    while (k && i < n && (v[i] & 0xc0) == 0x80 && (out[k - 1] & 0x80)) {   /* cut in the middle of a letter */
        if ((out[--k] & 0xc0) == 0xc0)
            break;
    }
    out[k] = 0;
}

static void phone_write(const char* path, const char* text)
{
    if (!ram_write(path, text, (unsigned)strlen(text)))
        chmod(path, 0600);
}

/* StartListUpdates: 1 the recent calls' properties (index, number, name, label, address book id, service, type, time, duration,
 * occurrences), 3 at most 25 (iOS gives 12 in CarPlay), 4 combine, 6 the favourites' properties, 8 no limit of ours. Once more
 * 10 s later unless a ListUpdate came. */
static void phone_lists_ask(void)
{
    unsigned char b[160], g[64];
    unsigned at, gn, i;
    for (gn = 0, i = 0; i <= 9; ++i)
        gn = prm(g, gn, i, 0, 0);
    at = prm(b, 0, 1, g, gn);
    at = prm_u16(b, at, 3, 25);
    at = prm_u8(b, at, 4, 1);
    for (gn = 0, i = 0; i <= 5; ++i)
        gn = prm(g, gn, i, 0, 0);
    at = prm(b, at, 6, g, gn);
    at = prm_u16(b, at, 8, 0);
    csm_send(0x4170, b, at);
}

static void phone_start(void)
{
    if (!g_phone.offered)
        return;
    say("iap2: the iPhone's recent calls asked for");
    phone_lists_ask();
    g_phone.again_at = ms_now() + 10000;
}

/* CallStateUpdate, after its status is known: number RemoteID 0, name DisplayName 1, CallUUID 4 (a new one is a new call) */
static void phone_call(int before, int st, int dir, const unsigned char* p, unsigned n)
{
    unsigned un = 0, rn = 0, nn = 0;
    const unsigned char* u = prm_find(p, n, 4, &un);
    const unsigned char* r = prm_find(p, n, 0, &rn);
    const unsigned char* nm = prm_find(p, n, 1, &nn);
    char b[256];
    if (!g_phone.offered)
        return;
    if (!before && st) {
        g_phone.number[0] = g_phone.name[0] = 0;
        g_phone.uuid_n = 0;
    }
    if (u && un && un <= sizeof(g_phone.uuid) && (un != g_phone.uuid_n || memcmp(u, g_phone.uuid, un))) {
        memcpy(g_phone.uuid, u, un);
        g_phone.uuid_n = un;
        g_phone.number[0] = g_phone.name[0] = 0;
    }
    if (r && rn && r[0])
        phone_text(g_phone.number, sizeof(g_phone.number), r, rn);
    if (nm && nn && nm[0])
        phone_text(g_phone.name, sizeof(g_phone.name), nm, nn);
    snprintf(b, sizeof(b), "%d %d\n%s\n%s\n", st, dir, g_phone.number, g_phone.name);
    phone_write(PHONE_CALL, b);
}

/* CommunicationsUpdate: 0 the signal strength, 0..5 bars */
static void phone_signal(const unsigned char* p, unsigned n)
{
    unsigned len;
    const unsigned char* v = prm_find(p, n, 0, &len);
    char b[8];
    if (!g_phone.offered || !v || len < 1 || v[0] > 5 || v[0] + 1 == g_phone.signal)
        return;
    g_phone.signal = v[0] + 1;
    snprintf(b, sizeof(b), "%u\n", v[0]);
    phone_write(PHONE_SIGNAL, b);
}

/* one entry of a list: 0 its index, 1 number, 2 name, 6 type (1 received, 2 dialled, 3 missed) */
static void phone_entry(struct phone_list* pl, const unsigned char* e, unsigned en, int fav)
{
    unsigned len, index = pl->n;
    const unsigned char* v;
    struct list_entry x;
    memset(&x, 0, sizeof(x));
    if ((v = prm_find(e, en, 0, &len)) != 0 && len == 2)
        index = get16(v);
    if ((v = prm_find(e, en, 1, &len)) != 0)
        phone_text(x.number, sizeof(x.number), v, len);
    if ((v = prm_find(e, en, 2, &len)) != 0)
        phone_text(x.name, sizeof(x.name), v, len);
    if (!fav && (v = prm_find(e, en, 6, &len)) != 0 && len >= 1)
        x.type = v[0];
    if (!pl->logged++) {
        char ids[96] = "";
        unsigned k = 0, a = 0;
        while (a + 4 <= en && k + 12 < sizeof(ids)) {
            const unsigned pn = get16(e + a);
            k += (unsigned)snprintf(ids + k, sizeof(ids) - k, " %u(%u)", get16(e + a + 2), pn >= 4 ? pn - 4 : 0);
            if (pn < 4)
                break;
            a += pn;
        }
        say("iap2: %s, the first one's parameters:%s", fav ? "favourites" : "recent calls", ids);
    }
    if (index >= LIST_MAX)
        return;
    pl->e[index] = x;
    if (pl->n <= index)
        pl->n = index + 1;
}

static void phone_list_file(const struct phone_list* pl, int fav, const char* path)
{
    static char b[LIST_FILE];
    unsigned i, at = 0, rows = 0;
    b[0] = 0;
    for (i = 0; i < pl->n && rows < LIST_ROWS; ++i) {
        const struct list_entry* x = &pl->e[i];
        char line[180];
        const int k = snprintf(line, sizeof(line), "%c\t%s\t%s\n", fav ? 'f' : x->type == 1 ? 'i' : x->type == 2 ? 'o' : x->type == 3 ? 'm' : '?',
                               x->number, x->name);
        if ((!x->number[0] && !x->name[0]) || k <= 0 || k >= (int)sizeof(line))
            continue;
        if (at + (unsigned)k >= sizeof(b))
            break;
        memcpy(b + at, line, (unsigned)k + 1);
        at += (unsigned)k;
        ++rows;
    }
    phone_write(path, b);
}

/* ListUpdate: 0 the recent calls are available, 1 one of them, 2 how many; 5, 6, 7 the same for the favourites. A list may come
 * in several updates: the count sets its length, each entry goes to its index. */
static void phone_lists(const unsigned char* p, unsigned n)
{
    unsigned a = 0;
    int rec = 0, fav = 0;
    if (!g_phone.offered)
        return;
    g_phone.seen = 1;
    while (a + 4 <= n) {
        const unsigned pl = get16(p + a), id = get16(p + a + 2);
        const unsigned char* v = p + a + 4;
        if (pl < 4 || a + pl > n)
            break;
        if (id == 1 || id == 6)
            phone_entry(id == 1 ? &g_phone.rec : &g_phone.fav, v, pl - 4, id == 6);
        else if ((id == 2 || id == 7) && pl - 4 == 2)
            (id == 2 ? &g_phone.rec : &g_phone.fav)->n = get16(v) < LIST_MAX ? get16(v) : LIST_MAX;
        rec |= id <= 2;
        fav |= id >= 5 && id <= 7;
        a += pl;
    }
    if (rec) {
        say("iap2: recent calls: %u", g_phone.rec.n);
        phone_list_file(&g_phone.rec, 0, PHONE_RECENTS);
    }
    if (fav) {
        say("iap2: favourites: %u", g_phone.fav.n);
        phone_list_file(&g_phone.fav, 1, PHONE_FAVOURITES);
    }
}

/* nbt-aad's commands. InitiateCall: 0 type 0 (a number), 1 the number, 2 service 1 (telephone). EndCall: 0 action 0 (end or
 * decline), first, then 1 the call's UUID. */
static void phone_command(void)
{
    char line[80];
    unsigned char b[128];
    unsigned at;
    int n;
    if (!g_phone.offered || (n = file_read(PHONE_CMD, line, sizeof(line) - 1)) < 0)
        return;
    line[n] = 0;
    if (!strchr(line, '\n') && n < (int)sizeof(line) - 1)
        return;   /* still being written: the next time round */
    unlink(PHONE_CMD);
    line[strcspn(line, "\r\n")] = 0;
    if (!strncmp(line, "dial ", 5) && line[5] && !line[5 + strspn(line + 5, "0123456789+*#,;()-. ")]) {
        at = prm_u8(b, 0, 0, 0);
        at = prm_str(b, at, 1, line + 5);
        at = prm_u8(b, at, 2, 1);
        say("iap2: the iPhone is asked to call the chosen number");
        csm_send(0x415a, b, at);
    } else if (!strcmp(line, "end") && g_phone.uuid_n) {
        at = prm_u8(b, 0, 0, 0);
        at = prm(b, at, 1, g_phone.uuid, g_phone.uuid_n);
        say("iap2: the iPhone is asked to end the call");
        csm_send(0x415c, b, at);
    } else
        say("iap2: a command from the cluster's list was not taken");
}

/* every turn of the link's loop, once it has started */
static void phone_step(void)
{
    if (g_phone.again_at && ms_now() >= g_phone.again_at) {
        g_phone.again_at = 0;
        if (!g_phone.seen) {
            say("iap2: no recent calls yet: asked again");
            phone_lists_ask();
        }
    }
    phone_command();
}

/* the link begins or ends: nothing of the last iPhone stays */
static void phone_over(void)
{
    memset(&g_phone, 0, sizeof(g_phone));
    unlink(PHONE_CALL);
    unlink(PHONE_SIGNAL);
    unlink(PHONE_RECENTS);
    unlink(PHONE_FAVOURITES);
    unlink(PHONE_CMD);
}

#endif

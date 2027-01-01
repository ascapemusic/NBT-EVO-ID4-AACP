/* nbt_carplay host test: one port for everything (cp_net_posix.c): whose a place in the waiting list is, and that nobody
 * waits at full speed on one that was given away.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "cp_net_posix.c"

struct cp_options g_opt;
volatile int g_stop;
static int g_bad;

static void check(const char* what, int ok)
{
    printf("%s: %s\n", ok ? "OK  " : "FAIL", what);
    g_bad += !ok;
}

/* a quiet connection from this loopback address, as the event connection's */
static int come(unsigned from, unsigned short port)
{
    struct sockaddr_in a;
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(from);
    if (bind(s, (struct sockaddr*)&a, sizeof(a)))
        return -1;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons(port);
    return connect(s, (struct sockaddr*)&a, sizeof(a)) ? -1 : s;
}

int main(void)
{
    struct net_addr iphone, peer;
    unsigned short port = 0, same = 0;
    int listener, place, stranger, own, c;
    long long t;
    memset(&iphone, 0, sizeof(iphone));
    iphone.ip[0] = 127;
    iphone.ip[3] = 1;
    net_init();
    net_share_port(1);
    listener = net_tcp_listen(18086, &port);
    place = net_tcp_listen(0, &same);
    check("a place on the main port", listener >= 0 && place >= 0 && port == same);
    /* another device comes between the place's opening and the word whose it is */
    stranger = come(0x7f000009, port);
    check("it gets the place", stranger >= 0 && net_accept(listener, &peer, 1000) == -2);
    net_listen_only(place, &iphone);
    check("the place is the iPhone's: nobody has come", net_accept(place, &peer, 200) == -2);
    own = come(0x7f000001, port);
    check("the iPhone comes", own >= 0 && net_accept(listener, &peer, 1000) == -2);
    c = net_accept(place, &peer, 1000);
    check("and gets it", c >= 0 && peer.ip[3] == 1);
    t = ms_now();
    c = net_accept(place, &peer, 300);
    t = ms_now() - t;
    check("asked for once more: it waits, and nobody comes", c == -2 && t >= 250);
    net_close(place);
    /* one that is closed again before it said anything does not take the place of the one still to come */
    place = net_tcp_listen(0, &same);
    net_listen_only(place, &iphone);
    close(come(0x7f000001, port));
    c = net_accept(listener, &peer, 1000);
    check("closed at once: not the place's", c >= 0 && net_accept(place, &peer, 200) == -2);
    close(c);
    close(own);
    own = come(0x7f000001, port);
    check("the next one is", own >= 0 && net_accept(listener, &peer, 1000) == -2 && (c = net_accept(place, &peer, 1000)) >= 0);
    close(c);
    net_close(place);
    {   /* 8 event connections, the picture and the data link */
        int p[11], i;
        for (i = 0; i < 11; ++i)
            p[i] = net_tcp_listen(0, &same);
        check("10 places", p[9] >= 0 && p[10] < 0);
        for (i = 0; i < 10; ++i)
            net_close(p[i]);
    }
    close(stranger);
    close(own);
    printf(g_bad ? "places: FAIL\n" : "places: all OK\n");
    return g_bad != 0;
}

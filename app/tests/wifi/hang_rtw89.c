/* PC test (test_stick_hang_host.c): rtw89's USB code and its glue. SPDX-License-Identifier: GPL-3.0-only */
#include "usb.c"
#include "rtw89_glue.c"
#include "hang.h"
static struct rtw89_dev* D;
static void t_start(void)
{
    static struct rtw89_usb_info info;
    static struct ieee80211_hw hw;
    struct rtw89_usb* p;
    int i;
    memset(&g, 0, sizeof(g));
    D = calloc(1, sizeof(*D) + sizeof(*p));
    D->hw = &hw; hw.priv = D;
    p = rtw89_usb_priv(D);
    p->rtwdev = D; p->udev = &g.udev; p->info = &info; p->vendor_req_buf = calloc(1, 64);
    for (i = 0; i < 3; ++i)
        p->out_pipe[i] = g.out_ep[i] = (u8)(5 + i);
    init_usb_anchor(&p->tx_submitted);
    g.u = g_stick; g.hw = &hw; g.nout = 3;
}
static int t_reg(void)
{
    const unsigned n = g_ctrl_n;
    rtw89_usb_ops_read32(D, 0x100);
    return g_ctrl_n > n && !g_ctrl_rc;
}
static void t_frame(void)
{
    struct rtw89_usb_tx_ctrl_block* c = calloc(1, sizeof(*c));
    static u8 b[100];
    c->rtwdev = D; c->txch = 0;
    skb_queue_head_init(&c->tx_ack_queue);
    if (rtw89_usb_write_port(D, 0, b, 100, c))
        free(c);
}
const struct family fam_rtw89 = {"rtw89", t_start, t_reg, t_frame};

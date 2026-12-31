/* PC test (test_stick_hang_host.c): mt76's USB code (as for MT7921AU and MT7925U) and its glue. SPDX-License-Identifier: GPL-3.0-only */
#include "mt792x_usb.c"
#include "mt76_glue.c"
#include "hang.h"
static struct mt792x_dev* D;
static void t_done(struct urb* u) { (void)u; }
static void t_start(void)
{
    static struct ieee80211_hw hw;
    struct ent e;
    memset(&g, 0, sizeof(g));
    D = calloc(1, sizeof(*D));
    hw.priv = D;
    g.u = g_stick; g.hw = &hw; g.intf.udev = &g.udev;
    memset(g.out_idx, -1, sizeof(g.out_idx));
    g.out_idx[5] = 0;
    D->mt76.dev = &g.intf.dev;
    usb_set_intfdata(&g.intf, D);
    mutex_init(&D->mt76.usb.usb_ctrl_mtx);
    D->mt76.usb.data = calloc(1, 64);
    mt792xu_reset_work_init(D);
    enter(&e);
    leave(&e);
}
static int t_reg(void)
{
    const unsigned n = g_ctrl_n;
    struct ent e;
    int r;
    enter(&e);
    r = mt792xu_check_bus(D);
    run_works();
    leave(&e);
    return !r && g_ctrl_n > n;
}
static void t_frame(void)
{
    static u8 b[100];
    struct urb u;
    struct ent e;
    memset(&u, 0, sizeof(u));
    u.pipe = usb_sndbulkpipe(&g.udev, 5); u.transfer_buffer = b; u.transfer_buffer_length = 100; u.complete = t_done;
    enter(&e);
    mt76k_usb_submit_urb(&u);
    leave(&e);
}
const struct family fam_mt76 = {"mt76", t_start, t_reg, t_frame};

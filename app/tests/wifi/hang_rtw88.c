/* PC test (test_stick_hang_host.c): rtw88's USB code and its glue. SPDX-License-Identifier: GPL-3.0-only */
#include "rtw88_glue.c"
#include "hang.h"
static void t_done(struct urb* u) { (void)u; }
static void t_start(void) { memset(&g, 0, sizeof(g)); g.u = g_stick; }
static int t_reg(void) { unsigned v = 0; return usb_control_msg(&g.udev, 0, 5, 0xc0, 0x100, 0, &v, 4, 500) == 4; }
static void t_frame(void)
{
    static u8 b[100];
    struct urb u;
    memset(&u, 0, sizeof(u));
    u.pipe = 1; u.transfer_buffer = b; u.transfer_buffer_length = 100; u.complete = t_done;
    usb_submit_urb(&u, 0);
}
const struct family fam_rtw88 = {"rtw88", t_start, t_reg, t_frame};

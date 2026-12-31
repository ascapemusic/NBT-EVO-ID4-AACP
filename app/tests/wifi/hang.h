/* PC test (test_stick_hang_host.c): what its parts share. SPDX-License-Identifier: GPL-3.0-only */
#ifndef TEST_HANG_H
#define TEST_HANG_H
struct wusb;
extern int g_ctrl_rc, g_out_rc;          /* what the pretend stick does: 0 = works, ETIMEDOUT = silent, else an error at once */
extern unsigned g_ctrl_n, g_out_n;       /* the transfers it was asked for */
extern struct wusb* g_stick;
void ok(const char* what, int v);
void pass_ms(unsigned ms);               /* the time of this test goes on */
unsigned now(void);
void fresh(void);                        /* a stick just plugged in, well */
int wusb_wedged(const struct wusb* u);
/* the three families' own code over wifi_usb.c: one register, one frame */
struct family {
    const char* name;
    void (*start)(void);
    int (*reg)(void);                    /* 1: the stick has answered */
    void (*frame)(void);
};
extern const struct family fam_rtw88, fam_rtw89, fam_mt76;
#endif

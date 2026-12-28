/* PC test, 2.3: the Wi-Fi stick always has a read waiting (wifi_usb.c), and what came is not disturbed by the next one.
 * SPDX-License-Identifier: GPL-3.0-only      Built by tests/test_carplay_host.sh wifi. */
#include <stdarg.h>
static int nanospin_ns(unsigned long n) { (void)n; return 0; }
#include "wifi_usb.c"
struct wusb_id WUSB_IDS[] = {{0, 0, 0, 0}};
void say(const char* f, ...) { (void)f; }
struct usbd_urb { unsigned len, status, actual; unsigned char* b; };
static struct { struct usbd_urb* u; struct usbd_pipe* p; usbd_cbf_t f; void* h; } g_held;
static int g_submits, g_refuse, g_aborts, bad;
static void ok(const char* w, int v) { printf("%s %s\n", v ? "ok  " : "FAIL", w); bad += !v; }
int usbd_setup_bulk(struct usbd_urb* u, _Uint32t fl, void* a, _Uint32t n) { (void)fl; u->b = a; u->len = n; return EOK; }
int usbd_io(struct usbd_urb* u, struct usbd_pipe* p, usbd_cbf_t f, void* h, _Uint32t t)
{ (void)t; if (g_refuse) return EIO; ++g_submits; g_held.u = u; g_held.p = p; g_held.f = f; g_held.h = h; return EOK; }
static void come(int c, unsigned n, unsigned st) { struct usbd_urb* u = g_held.u; g_held.u = 0; memset(u->b, c, n); u->actual = n; u->status = st; g_held.f(u, g_held.p, g_held.h); }
int usbd_urb_status(struct usbd_urb* u, _Uint32t* s, _Uint32t* a) { *s = u->status; *a = u->actual; return EOK; }
int usbd_abort_pipe(struct usbd_pipe* p) { (void)p; ++g_aborts; if (g_held.u) come(0, 0, USBD_STATUS_CMP_ERR | USBD_STATUS_ABORTED); return EOK; }
struct usbd_urb* usbd_alloc_urb(struct usbd_urb* l) { (void)l; return calloc(1, sizeof(struct usbd_urb)); }
struct usbd_urb* usbd_free_urb(struct usbd_urb* u) { free(u); return 0; }
void* usbd_alloc(size_t n) { return calloc(1, n); }
void usbd_free(void* p) { free(p); }
int usbd_open_pipe(struct usbd_device* d, usbd_descriptors_t* e, struct usbd_pipe** p) { (void)d; (void)e; *p = (struct usbd_pipe*)&g_submits; return EOK; }
int usbd_close_pipe(struct usbd_pipe* p) { (void)p; return EOK; }
/* not reached by this test */
int usbd_connect(usbd_connect_parm_t* p, struct usbd_connection** c) { (void)p; (void)c; return ENODEV; }
int usbd_disconnect(struct usbd_connection* c) { (void)c; return EOK; }
int usbd_attach(struct usbd_connection* c, usbd_device_instance_t* i, size_t e, struct usbd_device** d) { (void)c; (void)i; (void)e; (void)d; return ENODEV; }
int usbd_detach(struct usbd_device* d) { (void)d; return EOK; }
int usbd_setup_vendor(struct usbd_urb* u, _Uint32t f, _Uint16t r, _Uint16t t, _Uint16t v, _Uint16t i, void* a, _Uint32t n) { (void)r; (void)t; (void)v; (void)i; return usbd_setup_bulk(u, f, a, n); }
usbd_interface_descriptor_t* usbd_interface_descriptor(struct usbd_device* d, _Uint8t c, _Uint8t i, _Uint8t a, struct usbd_desc_node** n) { (void)d; (void)c; (void)i; (void)a; (void)n; return 0; }
usbd_descriptors_t* usbd_parse_descriptors(struct usbd_device* d, struct usbd_desc_node* i, _Uint8t t, int x, struct usbd_desc_node** o) { (void)d; (void)i; (void)t; (void)x; (void)o; return 0; }
static int all(const unsigned char* b, int c, int n) { int i; for (i = 0; i < n; ++i) if (b[i] != c) return 0; return 1; }
int main(void)
{
    struct wusb* u = calloc(1, sizeof(*u));
    usbd_descriptors_t ep;
    unsigned char b[512];
    unsigned char* first;
    int r, k;
    memset(&ep, 0, sizeof(ep));
    ep.endpoint.bEndpointAddress = 0x84;
    ok("the pipe", !pipe_setup(u, &ep, &u->in, 512)); u->nin = 1;
    r = wusb_in_pipe(u, 0, b, 512, 20);
    ok("nothing yet: one read waits in the stack", r == 0 && g_submits == 1 && g_held.u);
    r = wusb_in_pipe(u, 0, b, 512, 20);
    ok("... the same one, not another", r == 0 && g_submits == 1);
    first = g_held.u->b; come(0x11, 100, USBD_STATUS_CMP);
    r = wusb_in_pipe(u, 0, b, 512, 20);
    ok("100 bytes: right, and the next read waits already, in the other buffer", r == 100 && all(b, 0x11, 100) && g_submits == 2 && g_held.u && g_held.u->b != first);
    for (k = 0; k < 6 && r > 0; ++k) { come(0x20 + k, 512, USBD_STATUS_CMP); r = wusb_in_pipe(u, 0, b, 512, 20); if (r != 512 || !all(b, 0x20 + k, 512) || !g_held.u) r = -9; }
    ok("six more in a row, none mixed up", r == 512 && g_submits == 8);
    g_refuse = 1; come(0x55, 7, USBD_STATUS_CMP); r = wusb_in_pipe(u, 0, b, 512, 20);
    ok("the next read refused: what came is still given", r == 7 && b[6] == 0x55 && !g_held.u);
    r = wusb_in_pipe(u, 0, b, 512, 20); g_refuse = 0;
    ok("still refused: 0, not gone", r == 0);
    r = wusb_in_pipe(u, 0, b, 512, 20); ok("taken again: a read waits", r == 0 && g_held.u);
    come(0, 0, USBD_STATUS_CMP_ERR); r = wusb_in_pipe(u, 0, b, 512, 20); ok("an error: 0, then again", r == 0 && !g_held.u && wusb_in_pipe(u, 0, b, 512, 20) == 0 && g_held.u);
    come(0x66, 3, USBD_STATUS_CMP); u->gone = 1; r = wusb_in_pipe(u, 0, b, 512, 20); ok("pulled out: the last bytes, then -1", r == 3 && wusb_in_pipe(u, 0, b, 512, 20) == -1);
    u->gone = 0; wusb_in_pipe(u, 0, b, 512, 20);
    ok("closing ends the read that waits", wusb_close(u) == 0 && g_aborts == 1 && !g_held.u);
    printf(bad ? "FAILED\n" : "STICK READ TEST OK\n");
    return bad != 0;
}

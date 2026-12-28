/* PC test: which interface of a stick is its Wi-Fi (wifi_usb.c, wusb_open): one with Bluetooth too (Archer T2UB Nano: 0 and 1
 * Bluetooth, 2 Wi-Fi) and one without. SPDX-License-Identifier: GPL-3.0-only   Built by tests/test_carplay_host.sh wifi */
#include <stdarg.h>
static int nanospin_ns(unsigned long n) { (void)n; return 0; }
#include <unistd.h>
#define usleep(x) (void)(x)
#include "wifi_ids.h"
#include "wifi_usb.c"
struct wusb_id WUSB_IDS[] = {{0x2357, 0x013c, "RTL8821CU", 2}, {0x2357, 0x011e, "RTL8821AU", 0}, {0x0bda, 0x1a2b, "CD", WIFI_CHIP_CD}, {0, 0, 0, 0}};
static unsigned char g_sent[8][31]; static int g_nsent, g_leaves, g_refused; static unsigned g_lens[8];
struct usbd_urb { unsigned char* b; unsigned n; int in; };
static int bad, g_attached = -1, g_open_devs, g_busy = -1, g_pipes, g_face_of_pipes;
static unsigned char g_cls[4];
void say(const char* f, ...) { va_list a; va_start(a, f); printf("     "); vprintf(f, a); puts(""); va_end(a); }
static void ok(const char* w, int v) { printf("%s %s\n", v ? "ok  " : "FAIL", w); bad += !v; }
int usbd_connect(usbd_connect_parm_t* p, struct usbd_connection** c) { (void)p; *c = (struct usbd_connection*)&bad; return EOK; }
int usbd_disconnect(struct usbd_connection* c) { (void)c; return EOK; }
int usbd_attach(struct usbd_connection* c, usbd_device_instance_t* i, size_t e, struct usbd_device** d)
{ (void)c; (void)e; if ((int)i->iface == g_busy) return EBUSY; g_attached = (int)i->iface; ++g_open_devs; *d = (struct usbd_device*)&g_open_devs; return EOK; }
int usbd_detach(struct usbd_device* d) { (void)d; --g_open_devs; g_attached = -1; return EOK; }
usbd_interface_descriptor_t* usbd_interface_descriptor(struct usbd_device* d, _Uint8t c, _Uint8t i, _Uint8t a, struct usbd_desc_node** n)
{ static usbd_interface_descriptor_t f; (void)d; (void)c; (void)a; f.bInterfaceNumber = i; f.bInterfaceClass = g_cls[i]; *n = (struct usbd_desc_node*)(size_t)(i + 1); return &f; }
usbd_descriptors_t* usbd_parse_descriptors(struct usbd_device* d, struct usbd_desc_node* in, _Uint8t t, int x, struct usbd_desc_node** o)
{ static usbd_descriptors_t e; static const unsigned char ep[4] = {0x84, 5, 6, 8}; (void)d; (void)o;
  if (t == USB_DESC_DEVICE) return &e; if (x > 3) return 0; g_face_of_pipes = (int)(size_t)in - 1;
  e.endpoint.bEndpointAddress = ep[x]; e.endpoint.bmAttributes = 2; return &e; }
int usbd_open_pipe(struct usbd_device* d, usbd_descriptors_t* e, struct usbd_pipe** p) { (void)d; (void)e; ++g_pipes; *p = (struct usbd_pipe*)&bad; return EOK; }
int usbd_close_pipe(struct usbd_pipe* p) { (void)p; --g_pipes; return EOK; }
int usbd_abort_pipe(struct usbd_pipe* p) { (void)p; return EOK; }
struct usbd_urb* usbd_alloc_urb(struct usbd_urb* l) { (void)l; return calloc(1, sizeof(struct usbd_urb)); }
struct usbd_urb* usbd_free_urb(struct usbd_urb* u) { free(u); return 0; }
void* usbd_alloc(size_t n) { return calloc(1, n); }
void usbd_free(void* p) { free(p); }
int usbd_setup_bulk(struct usbd_urb* u, _Uint32t f, void* a, _Uint32t n) { u->b = a; u->n = n; u->in = (f & URB_DIR_IN) != 0; return EOK; }
int usbd_setup_vendor(struct usbd_urb* u, _Uint32t f, _Uint16t r, _Uint16t t, _Uint16t v, _Uint16t i, void* a, _Uint32t n) { (void)u; (void)f; (void)r; (void)t; (void)v; (void)i; (void)a; (void)n; return EOK; }
int usbd_io(struct usbd_urb* u, struct usbd_pipe* p, usbd_cbf_t f, void* h, _Uint32t t) { (void)t; if (!f) return EOK; if (g_refused) return EIO;
  if (!u->in) { if (g_nsent < 8) { memcpy(g_sent[g_nsent], u->b, 31); g_lens[g_nsent] = u->n; } ++g_nsent; if (g_leaves && g_nsent == g_leaves) removed(0, &g_inst[0]); } else u->n = 13;
  f(u, p, h); return EOK; }
int usbd_urb_status(struct usbd_urb* u, _Uint32t* s, _Uint32t* a) { *s = USBD_STATUS_CMP; *a = u->n; return EOK; }
static void plug(unsigned v, unsigned p, const char* cls, unsigned n, int alts)
{
    usbd_device_instance_t i; unsigned k, a;
    memset(g_have, 0, sizeof(g_have)); memset(&i, 0, sizeof(i)); i.ident.vendor = v; i.ident.device = p; i.config = 1; i.devno = 2;
    for (k = 0; k < n; ++k) { g_cls[k] = (unsigned char)cls[k]; i.iface = k; for (a = 0; a <= (k == 1 ? (unsigned)alts : 0); ++a) { i.alternate = a; inserted(0, &i); } }
}
int main(void)
{
    int i, k, twice = 0;
    struct wusb* u;
    const struct wifi_stick_id* s = wifi_stick(0x2357, 0x013c);
    ok("the T2UB Nano is in the list, for the RTL8821CU", s && s->chip == 2);
    wusb_start();
    plug(0x2357, 0x013c, "\xe0\xe0\xff", 3, 5); u = wusb_open();
    ok("Bluetooth on 0 and 1: the Wi-Fi is interface 2", u && u->inst.iface == 2 && g_attached == 2 && g_face_of_pipes == 2 && wusb_nin(u) == 1 && wusb_nout(u) == 3);
    ok("... and the others are let go", g_open_devs == 1); wusb_close(u); ok("closed", g_open_devs == 0 && g_pipes == 0);
    g_busy = 0; u = wusb_open(); ok("BMW holds the Bluetooth part: the Wi-Fi all the same", u && u->inst.iface == 2); wusb_close(u); g_busy = -1;
    plug(0x2357, 0x011e, "\xff", 1, 0); u = wusb_open(); ok("T2U Nano: interface 0 as before", u && u->inst.iface == 0 && g_face_of_pipes == 0); wusb_close(u);
    plug(0x2357, 0x011e, "\0", 1, 0); u = wusb_open(); ok("interface 0 of another class: as before", u && u->inst.iface == 0); wusb_close(u);
    plug(0x2357, 0x013c, "\xe0\xe0", 2, 0); u = wusb_open(); ok("only Bluetooth: no stick, nothing held", !u && g_open_devs == 0);
    s = wifi_stick(0x0bda, 0x1a2b); ok("the driver CD is in the list, as no chip", s && s->chip == WIFI_CHIP_CD && s->chip >= WIFI_CHIPS);
    plug(0x0bda, 0x1a2b, "\x08", 1, 0); k = wusb_eject();
    ok("CD: two commands of 31 bytes, allow removal and eject", k == 0 && g_nsent == 2 && g_lens[0] == 31 && g_lens[1] == 31 && !memcmp(g_sent[0], "USBC", 4) && g_sent[0][14] == 6 && g_sent[0][15] == 0x1e && g_sent[1][15] == 0x1b && g_sent[1][19] == 2 && g_sent[0][4] != g_sent[1][4]);
    ok("... nothing held after it", g_open_devs == 0 && g_pipes == 0);
    g_nsent = 0; g_leaves = 2; plug(0x0bda, 0x1a2b, "\x08", 1, 0); ok("it leaves at the eject: done", wusb_eject() == 0 && g_open_devs == 0); g_leaves = 0;
    g_refused = 1; plug(0x0bda, 0x1a2b, "\x08", 1, 0); ok("it takes nothing: says so", wusb_eject() == -1 && g_open_devs == 0); g_refused = 0;
    g_busy = 0; plug(0x0bda, 0x1a2b, "\x08", 1, 0); ok("BMW's drive program holds it: says so", wusb_eject() == -1); g_busy = -1;
    for (i = 0; WIFI_STICKS[i].vendor; ++i) for (k = 0; k < i; ++k) if (WIFI_STICKS[i].vendor == WIFI_STICKS[k].vendor && WIFI_STICKS[i].product == WIFI_STICKS[k].product) ++twice;
    printf("     %d IDs\n", i); ok("no ID twice, no iPhone, no MT7902", !twice && !wifi_stick(0x05ac, 0x12a8) && !wifi_stick(0x0e8d, 0x7902));
    printf(bad ? "FAILED\n" : "STICK INTERFACE TEST OK\n");
    return bad != 0;
}

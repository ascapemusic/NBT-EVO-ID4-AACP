/* PC tests: stands in for the car's USB stack (io-usb and libusbdi). The iPhone behind it is tests/test_carplay_cable.py, at
 * the unix socket FAKE_USB. Messages both ways: type, endpoint or number, 2 spare bytes, length (little-endian), data.
 *   to us: P devno (data: 1 = with the CarPlay configurations), R, D endpoint (bytes), c (answer to a control transfer)
 *   from us: C (request type, request, value, index, then bytes), S configuration, I alternate, O endpoint (bytes)
 * As seen in cars: a changed configuration is not reported to the connection that changed it, only to a new one; an
 * interface can be attached once; a file FAKE_HOLD names the process (BMW's iPod handler) that holds all of them.
 * It complains ("FAKE USB:") about a transfer with a time limit and about transfers left at the disconnect: both once brought
 * a head unit down (cp_usb.c, usb_xfer).
 * SPDX-License-Identifier: GPL-3.0-only */
#include <sys/usbdi.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

struct usbd_connection { usbd_funcs_t f; };   /* two at a time: cp_usb.c's and cp_power.c's */
struct usbd_device { usbd_device_instance_t i; struct usbd_connection* c; };
struct usbd_pipe { unsigned ep; struct usbd_urb* u; };
struct usbd_urb {
    unsigned char* b;
    unsigned n, request, rtype, value, index, control;
    _Uint32t status, actual;
    void (*f)(struct usbd_urb*, struct usbd_pipe*, void*);
    void* arg;
};
struct chunk { struct chunk* next; unsigned n, at; unsigned char b[1]; };

static pthread_mutex_t M = PTHREAD_MUTEX_INITIALIZER, W = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t C = PTHREAD_COND_INITIALIZER;
static int g_s = -1, g_present, g_devno, g_carplay, g_config = 1, g_reply = -1;
static unsigned char g_answer[256];
static struct usbd_connection* g_held[32];   /* interfaces attached, by which connection */
static struct usbd_connection* g_c[2];
static struct usbd_pipe* g_pipe[256];
static struct chunk* g_q[256];

/* configuration 6 as an iPhone's: PTP, the multiplexor, two NCM functions */
static const unsigned char IFC[6][3] = {{6, 1, 1}, {0xff, 0xfe, 2}, {2, 0x0d, 0}, {0x0a, 0, 1}, {2, 0x0d, 0}, {0x0a, 0, 1}};
static unsigned interfaces(unsigned cfg) { return cfg == 1 ? 1 : cfg <= 4 ? 2 : 6; }
static unsigned configs(void) { return g_carplay ? 6 : 4; }

static void out(int type, int no, const void* b, unsigned n)
{
    unsigned char h[8] = {(unsigned char)type, (unsigned char)no, 0, 0, n & 255, n >> 8 & 255, n >> 16 & 255, n >> 24};
    pthread_mutex_lock(&W);
    if (send(g_s, h, 8, MSG_NOSIGNAL) != 8 || (n && send(g_s, b, n, MSG_NOSIGNAL) != (ssize_t)n))
        g_present = 0;
    pthread_mutex_unlock(&W);
}

static usbd_device_instance_t instance(unsigned ifc)
{
    usbd_device_instance_t d;
    memset(&d, 0, sizeof(d));
    d.path = 1;
    d.devno = (unsigned char)g_devno;
    d.ident.vendor = 0x05ac;
    d.ident.device = 0x12a8;
    d.config = (unsigned)g_config;
    d.iface = ifc;
    return d;
}

static void report(int in)
{
    unsigned i, k;
    for (k = 0; k < 2; ++k) {
        struct usbd_connection* c = g_c[k];
        for (i = 0; c && i < interfaces((unsigned)g_config); ++i) {
            usbd_device_instance_t d = instance(i);
            (in ? c->f.insertion : c->f.removal)(c, &d);
        }
    }
}

/* ends the transfer waiting at a pipe; M is held */
static void finish(struct usbd_pipe* p, unsigned status, unsigned n)
{
    struct usbd_urb* u = p->u;
    if (!u)
        return;
    p->u = 0;
    u->status = status;
    u->actual = n;
    u->f(u, p, u->arg);
}

static void match(unsigned ep)
{
    struct usbd_pipe* p = g_pipe[ep];
    struct chunk* q = g_q[ep];
    unsigned k;
    if (!p || !p->u || !q)
        return;
    k = q->n - q->at < p->u->n ? q->n - q->at : p->u->n;
    memcpy(p->u->b, q->b + q->at, k);
    q->at += k;
    if (q->at == q->n) {
        g_q[ep] = q->next;
        free(q);
    }
    finish(p, 0x01000000, k);
}

static int all(void* b, unsigned n)
{
    unsigned at = 0;
    while (at < n) {
        const ssize_t r = recv(g_s, (char*)b + at, n - at, 0);
        if (r <= 0)
            return -1;
        at += (unsigned)r;
    }
    return 0;
}

static void* phone(void* a)
{
    unsigned char h[8];
    (void)a;
    while (!all(h, 8)) {
        const unsigned n = h[4] | h[5] << 8 | h[6] << 16 | (unsigned)h[7] << 24;
        struct chunk* q = (struct chunk*)calloc(1, sizeof(*q) + n);
        unsigned i;
        if (all(q->b, n))
            break;
        q->n = n;
        pthread_mutex_lock(&M);
        if (h[0] == 'D' && n) {
            struct chunk** e = &g_q[h[1]];
            while (*e)
                e = &(*e)->next;
            *e = q;
            q = 0;
            match(h[1]);
        } else if (h[0] == 'c') {
            memcpy(g_answer, q->b, n < sizeof(g_answer) ? n : sizeof(g_answer));
            g_reply = (int)n;
            pthread_cond_broadcast(&C);
        } else if (h[0] == 'P') {
            g_present = 1;
            g_devno = h[1];
            g_carplay = q->b[0];
            g_config = 1;
            pthread_mutex_unlock(&M);
            report(1);
            pthread_mutex_lock(&M);
        } else if (h[0] == 'R') {
            g_present = 0;
            g_reply = 0;
            memset(g_held, 0, sizeof(g_held));
            pthread_cond_broadcast(&C);
            for (i = 0; i < 256; ++i) {
                while (g_q[i]) {
                    struct chunk* x = g_q[i];
                    g_q[i] = x->next;
                    free(x);
                }
                if (g_pipe[i])
                    finish(g_pipe[i], 0x02000005, 0);
            }
            pthread_mutex_unlock(&M);
            report(0);
            pthread_mutex_lock(&M);
        }
        pthread_mutex_unlock(&M);
        free(q);
    }
    return 0;
}

static void* first_report(void* a)   /* what is plugged in, to a new connection only */
{
    struct usbd_connection* c = (struct usbd_connection*)a;
    unsigned i;
    usleep(20000);
    for (i = 0; g_present && i < interfaces((unsigned)g_config); ++i) {
        usbd_device_instance_t d = instance(i);
        c->f.insertion(c, &d);
    }
    return 0;
}

int usbd_connect(usbd_connect_parm_t* p, struct usbd_connection** c)
{
    pthread_t t;
    static pthread_mutex_t once = PTHREAD_MUTEX_INITIALIZER;
    if (p->ident->vendor != 0x05ac)
        return EINVAL;
    *c = (struct usbd_connection*)calloc(1, sizeof(**c));
    (*c)->f = *p->funcs;
    pthread_mutex_lock(&M);
    g_c[g_c[0] != 0] = *c;
    pthread_mutex_unlock(&M);
    pthread_mutex_lock(&once);      /* cp_power.c connects at the same time as cp_usb.c: one socket, one reader */
    if (g_s < 0) {
        struct sockaddr_un a;
        memset(&a, 0, sizeof(a));
        a.sun_family = AF_UNIX;
        snprintf(a.sun_path, sizeof(a.sun_path), "%s", getenv("FAKE_USB"));
        g_s = socket(AF_UNIX, SOCK_STREAM, 0);
        if (connect(g_s, (struct sockaddr*)&a, sizeof(a))) {
            pthread_mutex_unlock(&once);
            return ENODEV;
        }
        pthread_create(&t, 0, phone, 0);   /* it says first what is plugged in */
    } else
        pthread_create(&t, 0, first_report, *c);
    pthread_mutex_unlock(&once);
    pthread_detach(t);
    return EOK;
}

int usbd_disconnect(struct usbd_connection* c)
{
    unsigned i;
    pthread_mutex_lock(&M);
    for (i = 0; i < 256; ++i)
        if (g_pipe[i] && g_pipe[i]->u)
            printf("FAKE USB: a transfer is left at endpoint %02x\n", i);
    for (i = 0; i < 32; ++i)
        if (g_held[i] == c)
            g_held[i] = 0;
    for (i = 0; i < 2; ++i)
        if (g_c[i] == c)
            g_c[i] = 0;
    pthread_mutex_unlock(&M);
    (void)c;   /* kept: a report may still be on its way */
    printf("fake usb: disconnected\n");
    return EOK;
}

static int held_by_bmw(void)
{
    FILE* f = fopen(getenv("FAKE_HOLD"), "r");
    int pid = 0;
    if (!f)
        return 0;
    if (fscanf(f, "%d", &pid) != 1)
        pid = 0;
    fclose(f);
    return pid > 0 && !kill(pid, 0);
}

int usbd_attach(struct usbd_connection* c, usbd_device_instance_t* i, size_t extra, struct usbd_device** d)
{
    int r = EOK;
    (void)extra;
    pthread_mutex_lock(&M);
    if (!g_present || i->devno != g_devno || (int)i->config != g_config)
        r = ENODEV;
    else if (held_by_bmw() || g_held[i->iface])
        r = EBUSY;
    else {
        g_held[i->iface] = c;
        *d = (struct usbd_device*)calloc(1, sizeof(**d));
        (*d)->i = *i;
        (*d)->c = c;
    }
    pthread_mutex_unlock(&M);
    return r;
}

int usbd_detach(struct usbd_device* d)
{
    pthread_mutex_lock(&M);
    if (d->i.devno == g_devno && g_held[d->i.iface] == d->c)
        g_held[d->i.iface] = 0;
    pthread_mutex_unlock(&M);
    free(d);
    return EOK;
}

int usbd_select_config(struct usbd_device* d, _Uint8t n)
{
    (void)d;
    g_config = n;
    out('S', n, 0, 0);
    return EOK;
}

int usbd_select_interface(struct usbd_device* d, _Uint8t ifc, _Uint8t alt)
{
    if (d->i.iface != ifc)
        return EINVAL;
    out('I', alt, 0, 0);
    return EOK;
}

/* ---- descriptors: a node is 1 + 2 * interface + alternate ---- */

usbd_configuration_descriptor_t* usbd_configuration_descriptor(struct usbd_device* d, _Uint8t cfg, struct usbd_desc_node** n)
{
    static usbd_configuration_descriptor_t c = {9, 2};
    (void)d;
    (void)n;
    return cfg >= 1 && cfg <= configs() ? &c : 0;
}

usbd_interface_descriptor_t* usbd_interface_descriptor(struct usbd_device* d, _Uint8t cfg, _Uint8t ifc, _Uint8t alt, struct usbd_desc_node** n)
{
    static __thread usbd_interface_descriptor_t i;
    (void)d;
    if (cfg < 1 || cfg > configs() || ifc >= interfaces(cfg) || alt > (IFC[ifc][0] == 0x0a))
        return 0;
    i.bInterfaceNumber = ifc;
    i.bAlternateSetting = alt;
    i.bInterfaceClass = IFC[ifc][0];
    i.bInterfaceSubClass = IFC[ifc][1];
    i.bInterfaceProtocol = IFC[ifc][2];
    *n = (struct usbd_desc_node*)(uintptr_t)(1 + 2 * ifc + alt);
    return &i;
}

usbd_descriptors_t* usbd_parse_descriptors(struct usbd_device* d, struct usbd_desc_node* root, _Uint8t type, int k, struct usbd_desc_node** n)
{
    static usbd_descriptors_t dev = {.raw = {18, 1}}, mac = {.raw = {13, 0x24, 0x0f, 7}}, other = {.raw = {5, 0x24, 0}};
    static usbd_descriptors_t e[4] = {{.raw = {7, 5, 0x85, 2, 0, 2}}, {.raw = {7, 5, 0x04, 2, 0, 2}}, {.raw = {7, 5, 0x87, 2, 0, 2}}, {.raw = {7, 5, 0x06, 2, 0, 2}}},
                              irq = {.raw = {7, 5, 0x86, 3, 64, 0}};
    const unsigned at = (unsigned)(uintptr_t)root;
    (void)d;
    (void)n;
    if (type == USB_DESC_DEVICE)
        return k ? 0 : &dev;
    if (type == 0x24)
        return at == 5 && k < 2 ? (k ? &mac : &other) : 0;
    if (type != USB_DESC_ENDPOINT)
        return 0;
    if (at == 3 && k < 2)
        return &e[k];        /* the multiplexor */
    if (at == 8 && k < 2)
        return &e[2 + k];    /* NCM data, alternate 1 */
    return at == 5 && !k ? &irq : 0;
}

char* usbd_string(struct usbd_device* d, _Uint8t i, int lang)
{
    static char s[] = "02A0B0C0D0E0";
    (void)d;
    (void)lang;
    return i == 7 ? s : 0;
}

/* ---- transfers ---- */

int usbd_open_pipe(struct usbd_device* d, usbd_descriptors_t* e, struct usbd_pipe** p)
{
    (void)d;
    *p = (struct usbd_pipe*)calloc(1, sizeof(**p));
    (*p)->ep = e->raw[1] == USB_DESC_DEVICE ? 0 : e->endpoint.bEndpointAddress;
    if ((*p)->ep) {
        pthread_mutex_lock(&M);
        g_pipe[(*p)->ep] = *p;
        pthread_mutex_unlock(&M);
    }
    return EOK;
}

int usbd_close_pipe(struct usbd_pipe* p)
{
    free(p);   /* the control pipes only */
    return EOK;
}

int usbd_abort_pipe(struct usbd_pipe* p)
{
    pthread_mutex_lock(&M);
    finish(p, 0x08000000, 0);
    pthread_mutex_unlock(&M);
    return EOK;
}

struct usbd_urb* usbd_alloc_urb(struct usbd_urb* l)
{
    (void)l;
    return (struct usbd_urb*)calloc(1, sizeof(struct usbd_urb));
}

struct usbd_urb* usbd_free_urb(struct usbd_urb* u)
{
    free(u);
    return 0;
}

void* usbd_alloc(size_t n) { return calloc(1, n); }
void usbd_free(void* p) { free(p); }

int usbd_setup_vendor(struct usbd_urb* u, _Uint32t flags, _Uint16t request, _Uint16t rtype, _Uint16t value, _Uint16t index, void* b, _Uint32t n)
{
    (void)flags;
    u->control = 1;
    u->request = request;
    u->rtype = rtype;
    u->value = value;
    u->index = index;
    u->b = (unsigned char*)b;
    u->n = n;
    return EOK;
}

int usbd_setup_bulk(struct usbd_urb* u, _Uint32t flags, void* b, _Uint32t n)
{
    (void)flags;
    u->b = (unsigned char*)b;
    u->n = n;
    return EOK;
}

int usbd_setup_interrupt(struct usbd_urb* u, _Uint32t flags, void* b, _Uint32t n) { return usbd_setup_bulk(u, flags, b, n); }

int usbd_io(struct usbd_urb* u, struct usbd_pipe* p, void (*f)(struct usbd_urb*, struct usbd_pipe*, void*), void* arg, _Uint32t timeout)
{
    if (!g_present)
        return ENODEV;
    if (u->control && u->request == 0x40)   /* the extra current (cp_power.c): an iPhone takes it without a word */
        return EOK;
    if (u->control) {
        unsigned char m[80] = {(unsigned char)u->rtype, (unsigned char)u->request, u->value & 255, u->value >> 8, u->index & 255,
                               u->index >> 8, (unsigned char)u->n};
        const unsigned n = u->rtype & 0x80 ? 0 : u->n;
        memcpy(m + 7, u->b, n);
        pthread_mutex_lock(&M);
        g_reply = -1;
        out('C', 0, m, 7 + n);
        while (g_reply < 0)
            pthread_cond_wait(&C, &M);
        u->actual = (unsigned)g_reply < u->n ? (unsigned)g_reply : u->n;
        if (u->rtype & 0x80)
            memcpy(u->b, g_answer, u->actual);
        pthread_mutex_unlock(&M);
        return EOK;
    }
    if (timeout != USBD_TIME_INFINITY)
        printf("FAKE USB: a transfer with a time limit\n");
    u->f = f;
    u->arg = arg;
    if (!(p->ep & 0x80))
        out('O', (int)p->ep, u->b, u->n);
    pthread_mutex_lock(&M);
    if (p->u)
        printf("FAKE USB: two transfers at endpoint %02x\n", p->ep);
    p->u = u;
    if (p->ep & 0x80)
        match(p->ep);
    else
        finish(p, 0x01000000, u->n);
    pthread_mutex_unlock(&M);
    return EOK;
}

int usbd_urb_status(struct usbd_urb* u, _Uint32t* status, _Uint32t* n)
{
    *status = u->status;
    *n = u->actual;
    return EOK;
}

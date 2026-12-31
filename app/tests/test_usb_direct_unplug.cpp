// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The phone is unplugged after its session: whoever read from the link is gone by then and must not be called any more, also
// when io-usb never gave the reads back and the link had to stay. The real usb_direct.cpp as on the unit, with a pretend io-usb.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#define __QNX__ 1
#include "usb_direct.cpp"
#undef __QNX__

struct usbd_urb { void (*cb)(usbd_urb*, usbd_pipe*, void*); void* handle; bool queued; };
static std::vector<usbd_urb*> g_urbs;
static usbd_funcs_t* g_funcs;
static bool g_givesBack;     // the queued reads come back when their pipe is aborted
static long g_dummy[4];
static void giveBack() {
    for (size_t i = 0; i < g_urbs.size(); ++i)
        if (g_urbs[i]->queued) { g_urbs[i]->queued = false; g_urbs[i]->cb(g_urbs[i], NULL, g_urbs[i]->handle); }
}
int usbd_connect(usbd_connect_parm_t* p, usbd_connection** c) { g_funcs = p->funcs; *c = (usbd_connection*)g_dummy; return EOK; }
int usbd_disconnect(usbd_connection*) { return EOK; }
int usbd_attach(usbd_connection*, usbd_device_instance_t*, size_t, usbd_device** d) { *d = (usbd_device*)(g_dummy + 1); return EOK; }
int usbd_detach(usbd_device*) { return EOK; }
int usbd_reset_device(usbd_device*) { return EOK; }
int usbd_open_pipe(usbd_device*, usbd_descriptors_t* d, usbd_pipe** p) {
    *p = (usbd_pipe*)(g_dummy + (d->endpoint.bEndpointAddress & USB_ENDPOINT_IN ? 2 : 3));
    return EOK;
}
int usbd_close_pipe(usbd_pipe*) { return EOK; }
int usbd_abort_pipe(usbd_pipe*) { if (g_givesBack) giveBack(); return EOK; }
usbd_urb* usbd_alloc_urb(usbd_urb*) { g_urbs.push_back((usbd_urb*)calloc(1, sizeof(usbd_urb))); return g_urbs.back(); }
usbd_urb* usbd_free_urb(usbd_urb*) { return NULL; }
void* usbd_alloc(size_t n) { return malloc(n); }
void usbd_free(void* p) { free(p); }
int usbd_setup_vendor(usbd_urb*, _Uint32t, _Uint16t, _Uint16t, _Uint16t, _Uint16t, void*, _Uint32t) { return EOK; }
int usbd_setup_bulk(usbd_urb*, _Uint32t, void*, _Uint32t) { return EOK; }
int usbd_io(usbd_urb* u, usbd_pipe*, void (*cb)(usbd_urb*, usbd_pipe*, void*), void* handle, _Uint32t) {
    u->cb = cb; u->handle = handle; u->queued = true;
    return EOK;
}
int usbd_urb_status(usbd_urb*, _Uint32t* s, _Uint32t* n) { *s = USBD_STATUS_DEV_NOANSWER; *n = 0; return EOK; }
usbd_interface_descriptor_t* usbd_interface_descriptor(usbd_device*, _Uint8t, _Uint8t, _Uint8t, usbd_desc_node**) {
    static usbd_interface_descriptor_t d;
    return &d;
}
usbd_descriptors_t* usbd_parse_descriptors(usbd_device*, usbd_desc_node*, _Uint8t type, int k, usbd_desc_node**) {
    static usbd_descriptors_t e[2];
    if (type != USB_DESC_ENDPOINT || k > 1) return NULL;
    e[k].endpoint.bEndpointAddress = k ? 0x01 : 0x81;
    e[k].endpoint.bmAttributes = USB_ATTRIB_BULK;
    e[k].endpoint.wMaxPacketSize = 512;
    return &e[k];
}

struct Reader { bool here; int ends; };
static bool onRx(const uint8_t* data, size_t, void* user) {
    Reader* r = (Reader*)user;
    assert(r->here);             // it reads no more
    if (!data) ++r->ends;
    return true;
}

static void plugIn(_Uint8t devno, usbd_device_instance_t* i) {
    memset(i, 0, sizeof *i);
    i->devno = devno;
    i->ident.vendor = 0x18d1;
    i->ident.device = 0x2d00;
    g_funcs->insertion(NULL, i);
}

int main() {
    nbt::UsbDirect usb;
    assert(usb.start());
    usbd_device_instance_t phone;
    for (int givesBack = 1; givesBack >= 0; --givesBack) {
        g_givesBack = givesBack != 0;
        plugIn((_Uint8t)(3 + givesBack), &phone);
        const std::vector<std::string> keys = usb.accessories();
        assert(keys.size() == 1);
        nbt::UsbDirectLink* link = usb.open(keys[0]);
        Reader r = { true, 0 };
        assert(link && link->startRx(&onRx, &r));
        link->close();
        r.here = false;
        assert((usb.open(keys[0]) != NULL) == g_givesBack);   // reads that stayed: not again before the replug
        g_funcs->removal(NULL, &phone);
        if (!g_givesBack) giveBack();                         // and late ones
        assert(usb.accessories().empty());
        printf("reads %s: the unplug calls nobody\n", g_givesBack ? "given back" : "kept by io-usb");
    }
    // Unplugged while it reads: the reader is told, once.
    plugIn(9, &phone);
    nbt::UsbDirectLink* link = usb.open(usb.accessories()[0]);
    Reader r = { true, 0 };
    assert(link && link->startRx(&onRx, &r));
    g_funcs->removal(NULL, &phone);
    giveBack();
    assert(r.ends == 1);
    printf("test_usb_direct_unplug OK\n");
    fflush(stdout);
    _exit(0);
}

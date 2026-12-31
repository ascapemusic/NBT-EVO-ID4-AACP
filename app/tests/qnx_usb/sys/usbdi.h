/* PC tests: what cp_usb.c uses of QNX's USB client library, for tests/carplay_fake_usb.c.
 * SPDX-License-Identifier: GPL-3.0-only */
#ifndef FAKE_USBDI_H
#define FAKE_USBDI_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
typedef uint8_t _Uint8t;
typedef uint16_t _Uint16t;
typedef uint32_t _Uint32t;
#define EOK 0
#define USB_VERSION 0x0200
#define USBD_VERSION 0x0101
#define USBD_CONNECT_WILDCARD 0xffffffffu
#define USBD_TIME_INFINITY 0xffffffffu
#define URB_DIR_IN 1
#define URB_DIR_OUT 2
#define URB_DIR_NONE 3
#define URB_SHORT_XFER_OK 4
#define USB_DESC_DEVICE 1
#define USB_DESC_ENDPOINT 5
#define USB_RECIPIENT_DEVICE 0
#define USB_TYPE_VENDOR 0x40
#define USB_DIRECTION_HOST 0x80
#define _USBDI_NFUNCS 3
struct usbd_connection;
struct usbd_desc_node;
struct usbd_device;
struct usbd_pipe;
struct usbd_urb;
typedef struct { _Uint8t bLength, bDescriptorType; } usbd_configuration_descriptor_t;
typedef struct { _Uint8t bLength, bDescriptorType, bInterfaceNumber, bAlternateSetting, bNumEndpoints, bInterfaceClass,
                 bInterfaceSubClass, bInterfaceProtocol, iInterface; } usbd_interface_descriptor_t;
typedef struct { _Uint8t bLength, bDescriptorType, bEndpointAddress, bmAttributes; _Uint16t wMaxPacketSize; } usbd_endpoint_descriptor_t;
typedef union { usbd_endpoint_descriptor_t endpoint; usbd_interface_descriptor_t interface; _Uint8t raw[16]; } usbd_descriptors_t;
typedef struct { _Uint32t vendor, device, dclass, subclass, protocol; } usbd_device_ident_t;
typedef struct { _Uint8t path, devno; _Uint16t generation; usbd_device_ident_t ident; _Uint32t config, iface, alternate; } usbd_device_instance_t;
typedef struct {
    _Uint32t nentries;
    void (*insertion)(struct usbd_connection*, usbd_device_instance_t*);
    void (*removal)(struct usbd_connection*, usbd_device_instance_t*);
    void (*event)(struct usbd_connection*, usbd_device_instance_t*, _Uint16t);
} usbd_funcs_t;
typedef struct { _Uint16t vusb, vusbd; usbd_device_ident_t* ident; usbd_funcs_t* funcs; _Uint16t connect_wait; int evtprio; } usbd_connect_parm_t;
int usbd_connect(usbd_connect_parm_t*, struct usbd_connection**);
int usbd_disconnect(struct usbd_connection*);
int usbd_attach(struct usbd_connection*, usbd_device_instance_t*, size_t, struct usbd_device**);
int usbd_detach(struct usbd_device*);
int usbd_select_config(struct usbd_device*, _Uint8t);
int usbd_select_interface(struct usbd_device*, _Uint8t, _Uint8t);
int usbd_open_pipe(struct usbd_device*, usbd_descriptors_t*, struct usbd_pipe**);
int usbd_close_pipe(struct usbd_pipe*);
int usbd_abort_pipe(struct usbd_pipe*);
struct usbd_urb* usbd_alloc_urb(struct usbd_urb*);
struct usbd_urb* usbd_free_urb(struct usbd_urb*);
void* usbd_alloc(size_t);
void usbd_free(void*);
int usbd_setup_vendor(struct usbd_urb*, _Uint32t, _Uint16t, _Uint16t, _Uint16t, _Uint16t, void*, _Uint32t);
int usbd_setup_bulk(struct usbd_urb*, _Uint32t, void*, _Uint32t);
int usbd_setup_interrupt(struct usbd_urb*, _Uint32t, void*, _Uint32t);
int usbd_io(struct usbd_urb*, struct usbd_pipe*, void (*)(struct usbd_urb*, struct usbd_pipe*, void*), void*, _Uint32t);
int usbd_urb_status(struct usbd_urb*, _Uint32t*, _Uint32t*);
usbd_descriptors_t* usbd_parse_descriptors(struct usbd_device*, struct usbd_desc_node*, _Uint8t, int, struct usbd_desc_node**);
char* usbd_string(struct usbd_device*, _Uint8t, int);
usbd_configuration_descriptor_t* usbd_configuration_descriptor(struct usbd_device*, _Uint8t, struct usbd_desc_node**);
usbd_interface_descriptor_t* usbd_interface_descriptor(struct usbd_device*, _Uint8t, _Uint8t, _Uint8t, struct usbd_desc_node**);
#endif

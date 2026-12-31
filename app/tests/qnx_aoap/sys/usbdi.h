/* PC tests: qnx_usb/sys/usbdi.h with what usb_direct.cpp uses besides, for tests/test_usb_direct_unplug.cpp.
 * SPDX-License-Identifier: GPL-3.0-only */
#include "../../qnx_usb/sys/usbdi.h"
#define USBD_CONNECT_WAIT 30
#define USB_DESC_CONFIGURATION 2
#define USB_DESC_INTERFACE 4
#define USB_ENDPOINT_IN 0x80
#define USB_ATTRIB_BULK 2
#define USB_DIRECTION_DEVICE 0
#define USBD_URB_STATUS_MASK 0xff000000u
#define USBD_USB_STATUS_MASK 0x00ffffffu
#define USBD_STATUS_CMP 0x01000000u
#define USBD_STATUS_TIMEOUT 0x04000000u
#define USBD_STATUS_STALL 4
#define USBD_STATUS_DEV_NOANSWER 5
int usbd_reset_device(struct usbd_device*);

/* Stand-in for libdragon's usb.h: tests/usb_card_test.c is the cable. */
#ifndef USB_STUB_H
#define USB_STUB_H
#include <stdint.h>
#define DATATYPE_TEXT 0x01
#define DATATYPE_RAWBINARY 0x02
#define USBHEADER_GETTYPE(header) (((header) & 0xFF000000) >> 24)
#define USBHEADER_GETSIZE(header) ((int) ((header) & 0x00FFFFFF))
uint32_t usb_poll (void);
void usb_read (void *buffer, int size);
void usb_purge (void);
char usb_write (int type, const void *data, int size);
#endif

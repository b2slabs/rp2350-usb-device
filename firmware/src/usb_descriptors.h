#ifndef USB_DESCRIPTORS_H_
#define USB_DESCRIPTORS_H_

// Vendor-specific control-transfer requests (bRequest values), all with
// bmRequestType.type == TUSB_REQ_TYPE_VENDOR.
//
// 0x01/0x02 are reserved by the WebUSB / Microsoft OS 2.0 conventions (the
// browser and Windows issue these themselves to fetch descriptors) - our own
// commands start at 0x10 to avoid colliding with them.
enum {
  VENDOR_REQUEST_WEBUSB     = 1,
  VENDOR_REQUEST_MICROSOFT  = 2,

  VENDOR_REQUEST_GET_TEMP   = 0x10, // -> 4 bytes, little-endian float, degrees C
  VENDOR_REQUEST_GET_RANDOM = 0x11, // -> wLength bytes (capped) of random data
  VENDOR_REQUEST_SET_LED    = 0x12, // <- wValue: 0 or 1, sets onboard LED
};

// Cap on how many random bytes we'll hand back in one GET_RANDOM transfer.
#define VENDOR_GET_RANDOM_MAX_LEN 64

extern uint8_t const desc_ms_os_20[];

#endif /* USB_DESCRIPTORS_H_ */

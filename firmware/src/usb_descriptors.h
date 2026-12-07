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

  // SPI/I2C/UART bridge. Pin assignment is shared across all three commands
  // below via SET_PINS/GET_PINS; see bridge_pins.h for the protocol IDs and
  // default pins, and bridge_spi.h/bridge_i2c.h/bridge_uart.h for per-protocol
  // config/transfer details.
  VENDOR_REQUEST_SET_PINS   = 0x20, // <- wIndex: protocol ID, data: pin bytes (count depends on protocol)
  VENDOR_REQUEST_GET_PINS   = 0x21, // -> wIndex: protocol ID, data: pin bytes (count depends on protocol)

  VENDOR_REQUEST_SPI_CONFIG = 0x22, // <- bridge_spi_config_t
  VENDOR_REQUEST_SPI_XFER   = 0x23, // OUT: tx bytes (latches + clocks transfer); IN: rx bytes from that transfer

  VENDOR_REQUEST_I2C_CONFIG = 0x24, // <- bridge_i2c_config_t
  VENDOR_REQUEST_I2C_WRITE  = 0x25, // <- wValue: 7-bit address, data: bytes to write
  VENDOR_REQUEST_I2C_READ   = 0x26, // <- wValue: 7-bit address; -> wLength bytes read

  VENDOR_REQUEST_UART_CONFIG = 0x27, // <- bridge_uart_config_t (TX/RX themselves go over the bulk endpoints)
};

// Cap on how many random bytes we'll hand back in one GET_RANDOM transfer.
#define VENDOR_GET_RANDOM_MAX_LEN 64

// Cap on the data stage of any bridge control transfer (SET_PINS payload,
// SPI_CONFIG/I2C_CONFIG/UART_CONFIG struct, SPI_XFER/I2C_WRITE/I2C_READ bytes).
#define VENDOR_BRIDGE_CTRL_MAX_LEN 64

extern uint8_t const desc_ms_os_20[];

#endif /* USB_DESCRIPTORS_H_ */

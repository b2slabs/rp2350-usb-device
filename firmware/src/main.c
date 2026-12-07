// RP2350 USB vendor device demo.
//
// Exposes custom vendor control requests over USB so a browser (via
// WebUSB) can read live data straight off the chip and control it:
//   - GET_TEMP   (0x10): on-die temperature sensor, as a float32 in degrees C
//   - GET_RANDOM (0x11): wLength bytes from the hardware RNG
//   - SET_LED    (0x12): sets the onboard LED on/off from wValue
//
// Pairs with the WebUSB site in docs/ - see README.md for build/flash/run
// instructions and the Linux udev rule needed for permission to open the
// device from Chrome.

#include <string.h>

#include "bsp/board_api.h"
#include "tusb.h"
#include "usb_descriptors.h"

#include "hardware/adc.h"
#include "pico/rand.h"

#include "bridge_i2c.h"
#include "bridge_pins.h"
#include "bridge_spi.h"
#include "bridge_uart.h"

enum {
  BLINK_NOT_MOUNTED = 250,
  BLINK_MOUNTED     = 1000,
  BLINK_SUSPENDED   = 2500,
};

static uint32_t blink_interval_ms = BLINK_NOT_MOUNTED;
static bool led_manual_override = false;

#define LANDING_PAGE_URL "b2slabs.github.io/rp2350-usb-device/"

const tusb_desc_webusb_url_t desc_url = {
  .bLength         = 3 + sizeof(LANDING_PAGE_URL) - 1,
  .bDescriptorType = 3, // WEBUSB URL descriptor type
  .bScheme         = 1, // 1: https
  .url             = LANDING_PAGE_URL,
};

static void led_blinking_task(void);
static float read_onboard_temperature_c(void);

int main(void) {
  board_init();

  tusb_rhport_init_t dev_init = {
    .role  = TUSB_ROLE_DEVICE,
    .speed = TUSB_SPEED_AUTO,
  };
  tusb_init(BOARD_TUD_RHPORT, &dev_init);

  if (board_init_after_tusb) {
    board_init_after_tusb();
  }

  adc_init();
  adc_set_temp_sensor_enabled(true);
  adc_select_input(4); // channel 4 is the on-die temperature sensor

  bridge_spi_init();
  bridge_i2c_init();
  bridge_uart_init();

  while (1) {
    tud_task();
    led_blinking_task();
    bridge_uart_task();
  }
}

//--------------------------------------------------------------------+
// Device callbacks
//--------------------------------------------------------------------+

void tud_mount_cb(void) {
  blink_interval_ms = BLINK_MOUNTED;
}

void tud_umount_cb(void) {
  blink_interval_ms = BLINK_NOT_MOUNTED;
  led_manual_override = false;
}

void tud_suspend_cb(bool remote_wakeup_en) {
  (void) remote_wakeup_en;
  blink_interval_ms = BLINK_SUSPENDED;
}

void tud_resume_cb(void) {
  blink_interval_ms = tud_mounted() ? BLINK_MOUNTED : BLINK_NOT_MOUNTED;
}

//--------------------------------------------------------------------+
// Vendor control transfers
//--------------------------------------------------------------------+

// Shared scratch buffer for the data stage of any bridge OUT request
// (SET_PINS payload, *_CONFIG struct, SPI_XFER/I2C_WRITE bytes). Safe to
// share: the control endpoint only ever has one transfer in flight.
static uint8_t bridge_ctrl_buf[VENDOR_BRIDGE_CTRL_MAX_LEN];

bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request) {
  if (request->bmRequestType_bit.type != TUSB_REQ_TYPE_VENDOR) return false;

  // IN requests and zero-payload OUT requests are fully handled at SETUP;
  // every other stage is just acknowledged.
  if (stage != CONTROL_STAGE_SETUP && stage != CONTROL_STAGE_DATA) return true;

  switch (request->bRequest) {
    case VENDOR_REQUEST_WEBUSB:
      if (stage != CONTROL_STAGE_SETUP) return true;
      // browser fetching the landing-page URL named in the BOS descriptor
      return tud_control_xfer(rhport, request, (void *) (uintptr_t) &desc_url, desc_url.bLength);

    case VENDOR_REQUEST_MICROSOFT: {
      if (stage != CONTROL_STAGE_SETUP) return true;
      // Windows fetching the MS OS 2.0 descriptor set
      if (request->wIndex != 7) return false;
      uint16_t total_len;
      memcpy(&total_len, desc_ms_os_20 + 8, 2);
      return tud_control_xfer(rhport, request, (void *) (uintptr_t) desc_ms_os_20, total_len);
    }

    case VENDOR_REQUEST_GET_TEMP: {
      if (stage != CONTROL_STAGE_SETUP) return true;
      static float temp_c;
      temp_c = read_onboard_temperature_c();
      return tud_control_xfer(rhport, request, &temp_c, sizeof(temp_c));
    }

    case VENDOR_REQUEST_GET_RANDOM: {
      if (stage != CONTROL_STAGE_SETUP) return true;
      static uint8_t buf[VENDOR_GET_RANDOM_MAX_LEN];
      uint16_t len = request->wLength;
      if (len > sizeof(buf)) len = sizeof(buf);

      for (uint16_t i = 0; i < len; i += 8) {
        uint64_t r = get_rand_64();
        memcpy(buf + i, &r, (len - i < 8) ? (len - i) : 8);
      }

      return tud_control_xfer(rhport, request, buf, len);
    }

    case VENDOR_REQUEST_SET_LED:
      if (stage != CONTROL_STAGE_SETUP) return true;
      led_manual_override = true;
      board_led_write(request->wValue != 0);
      return tud_control_xfer(rhport, request, NULL, 0);

    case VENDOR_REQUEST_SET_PINS:
      if (stage == CONTROL_STAGE_SETUP) {
        if (request->wLength > sizeof(bridge_ctrl_buf)) return false;
        return tud_control_xfer(rhport, request, bridge_ctrl_buf, request->wLength);
      }
      // CONTROL_STAGE_DATA: bridge_ctrl_buf now holds the pin bytes.
      switch (request->wIndex) {
        case BRIDGE_PROTO_UART:
          if (request->wLength != 2) return false;
          return bridge_uart_set_pins(bridge_ctrl_buf[0], bridge_ctrl_buf[1]);
        case BRIDGE_PROTO_I2C:
          if (request->wLength != 2) return false;
          return bridge_i2c_set_pins(bridge_ctrl_buf[0], bridge_ctrl_buf[1]);
        case BRIDGE_PROTO_SPI:
          if (request->wLength != 4) return false;
          return bridge_spi_set_pins(bridge_ctrl_buf[0], bridge_ctrl_buf[1], bridge_ctrl_buf[2], bridge_ctrl_buf[3]);
        default:
          return false;
      }

    case VENDOR_REQUEST_GET_PINS: {
      if (stage != CONTROL_STAGE_SETUP) return true;
      static uint8_t pins[4];
      uint16_t len;
      switch (request->wIndex) {
        case BRIDGE_PROTO_UART:
          bridge_uart_get_pins(&pins[0], &pins[1]);
          len = 2;
          break;
        case BRIDGE_PROTO_I2C:
          bridge_i2c_get_pins(&pins[0], &pins[1]);
          len = 2;
          break;
        case BRIDGE_PROTO_SPI:
          bridge_spi_get_pins(&pins[0], &pins[1], &pins[2], &pins[3]);
          len = 4;
          break;
        default:
          return false;
      }
      return tud_control_xfer(rhport, request, pins, len);
    }

    case VENDOR_REQUEST_SPI_CONFIG:
      if (stage == CONTROL_STAGE_SETUP) {
        if (request->wLength != sizeof(bridge_spi_config_t)) return false;
        return tud_control_xfer(rhport, request, bridge_ctrl_buf, request->wLength);
      }
      return bridge_spi_configure((bridge_spi_config_t const *) bridge_ctrl_buf);

    case VENDOR_REQUEST_SPI_XFER:
      if (request->bmRequestType_bit.direction == TUSB_DIR_IN) {
        if (stage != CONTROL_STAGE_SETUP) return true;
        uint16_t len = request->wLength;
        if (len > bridge_spi_last_rx_len()) len = bridge_spi_last_rx_len();
        return tud_control_xfer(rhport, request, (void *) (uintptr_t) bridge_spi_last_rx(), len);
      }
      if (stage == CONTROL_STAGE_SETUP) {
        if (request->wLength > sizeof(bridge_ctrl_buf)) return false;
        return tud_control_xfer(rhport, request, bridge_ctrl_buf, request->wLength);
      }
      return bridge_spi_transfer(bridge_ctrl_buf, request->wLength);

    case VENDOR_REQUEST_I2C_CONFIG:
      if (stage == CONTROL_STAGE_SETUP) {
        if (request->wLength != sizeof(bridge_i2c_config_t)) return false;
        return tud_control_xfer(rhport, request, bridge_ctrl_buf, request->wLength);
      }
      return bridge_i2c_configure((bridge_i2c_config_t const *) bridge_ctrl_buf);

    case VENDOR_REQUEST_I2C_WRITE:
      if (stage == CONTROL_STAGE_SETUP) {
        if (request->wLength > sizeof(bridge_ctrl_buf)) return false;
        return tud_control_xfer(rhport, request, bridge_ctrl_buf, request->wLength);
      }
      return bridge_i2c_write((uint8_t) request->wValue, bridge_ctrl_buf, request->wLength);

    case VENDOR_REQUEST_I2C_READ: {
      if (stage != CONTROL_STAGE_SETUP) return true;
      if (!bridge_i2c_read((uint8_t) request->wValue, request->wLength)) return false;
      return tud_control_xfer(rhport, request, (void *) (uintptr_t) bridge_i2c_last_rx(), bridge_i2c_last_rx_len());
    }

    case VENDOR_REQUEST_UART_CONFIG:
      if (stage == CONTROL_STAGE_SETUP) {
        if (request->wLength != sizeof(bridge_uart_config_t)) return false;
        return tud_control_xfer(rhport, request, bridge_ctrl_buf, request->wLength);
      }
      return bridge_uart_configure((bridge_uart_config_t const *) bridge_ctrl_buf);

    default:
      return false; // stall unknown vendor requests
  }
}

//--------------------------------------------------------------------+
// On-die temperature sensor
//--------------------------------------------------------------------+

static float read_onboard_temperature_c(void) {
  const float conversion_factor = 3.3f / (1 << 12);
  float voltage = adc_read() * conversion_factor;
  return 27.0f - (voltage - 0.706f) / 0.001721f;
}

//--------------------------------------------------------------------+
// LED heartbeat
//--------------------------------------------------------------------+

static void led_blinking_task(void) {
  static uint32_t start_ms = 0;
  static bool led_state = false;

  if (led_manual_override) return;
  if (board_millis() - start_ms < blink_interval_ms) return;
  start_ms += blink_interval_ms;

  board_led_write(led_state);
  led_state = !led_state;
}

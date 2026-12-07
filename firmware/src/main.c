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

  while (1) {
    tud_task();
    led_blinking_task();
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

bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request) {
  // only act on the setup stage; just acknowledge data/ack stages
  if (stage != CONTROL_STAGE_SETUP) return true;

  if (request->bmRequestType_bit.type != TUSB_REQ_TYPE_VENDOR) return false;

  switch (request->bRequest) {
    case VENDOR_REQUEST_WEBUSB:
      // browser fetching the landing-page URL named in the BOS descriptor
      return tud_control_xfer(rhport, request, (void *) (uintptr_t) &desc_url, desc_url.bLength);

    case VENDOR_REQUEST_MICROSOFT: {
      // Windows fetching the MS OS 2.0 descriptor set
      if (request->wIndex != 7) return false;
      uint16_t total_len;
      memcpy(&total_len, desc_ms_os_20 + 8, 2);
      return tud_control_xfer(rhport, request, (void *) (uintptr_t) desc_ms_os_20, total_len);
    }

    case VENDOR_REQUEST_GET_TEMP: {
      static float temp_c;
      temp_c = read_onboard_temperature_c();
      return tud_control_xfer(rhport, request, &temp_c, sizeof(temp_c));
    }

    case VENDOR_REQUEST_GET_RANDOM: {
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
      led_manual_override = true;
      board_led_write(request->wValue != 0);
      return tud_control_xfer(rhport, request, NULL, 0);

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

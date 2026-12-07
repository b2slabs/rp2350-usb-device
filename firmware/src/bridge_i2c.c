#include "bridge_i2c.h"
#include "bridge_pins.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "usb_descriptors.h"

// This bridge always uses the I2C1 peripheral; the pins below are I2C1's
// valid alternate-function candidates on RP2350 (same mux layout as RP2040).
static uint8_t const SDA_CANDIDATES[] = {2, 6, 10, 14, 18, 22, 26};
static uint8_t const SCL_CANDIDATES[] = {3, 7, 11, 15, 19, 23, 27};

static uint8_t pin_sda, pin_scl;
static uint8_t rx_buf[VENDOR_BRIDGE_CTRL_MAX_LEN];
static uint16_t rx_len;

static bool in_set(uint8_t pin, uint8_t const *set, uint16_t count) {
  for (uint16_t i = 0; i < count; i++) {
    if (set[i] == pin) return true;
  }
  return false;
}

static void claim_pins(void) {
  gpio_set_function(pin_sda, GPIO_FUNC_I2C);
  gpio_set_function(pin_scl, GPIO_FUNC_I2C);
  gpio_pull_up(pin_sda);
  gpio_pull_up(pin_scl);
}

void bridge_i2c_init(void) {
  i2c_init(i2c1, 100 * 1000);
  pin_sda = BRIDGE_I2C_DEFAULT_SDA;
  pin_scl = BRIDGE_I2C_DEFAULT_SCL;
  claim_pins();
}

bool bridge_i2c_set_pins(uint8_t sda, uint8_t scl) {
  if (!in_set(sda, SDA_CANDIDATES, sizeof(SDA_CANDIDATES))) return false;
  if (!in_set(scl, SCL_CANDIDATES, sizeof(SCL_CANDIDATES))) return false;

  pin_sda = sda;
  pin_scl = scl;
  claim_pins();
  return true;
}

void bridge_i2c_get_pins(uint8_t *sda, uint8_t *scl) {
  *sda = pin_sda;
  *scl = pin_scl;
}

bool bridge_i2c_configure(bridge_i2c_config_t const *cfg) {
  i2c_set_baudrate(i2c1, cfg->baudrate_hz);
  return true;
}

bool bridge_i2c_write(uint8_t addr, uint8_t const *data, uint16_t len) {
  int result = i2c_write_blocking(i2c1, addr, data, len, false);
  return result == (int) len;
}

bool bridge_i2c_read(uint8_t addr, uint16_t len) {
  if (len > sizeof(rx_buf)) return false;

  int result = i2c_read_blocking(i2c1, addr, rx_buf, len, false);
  if (result != (int) len) return false;

  rx_len = len;
  return true;
}

uint8_t const *bridge_i2c_last_rx(void) {
  return rx_buf;
}

uint16_t bridge_i2c_last_rx_len(void) {
  return rx_len;
}

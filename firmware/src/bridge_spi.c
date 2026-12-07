#include <string.h>

#include "bridge_pins.h"
#include "bridge_spi.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "usb_descriptors.h"

// This bridge always uses the SPI1 peripheral; the pins below are SPI1's
// valid alternate-function candidates on RP2350 (same mux layout as RP2040).
static uint8_t const MISO_CANDIDATES[] = {8, 12, 24, 28};
static uint8_t const CS_CANDIDATES[]   = {9, 13, 25, 29};
static uint8_t const SCK_CANDIDATES[]  = {10, 14, 26};
static uint8_t const MOSI_CANDIDATES[] = {11, 15, 27};

static uint8_t pin_miso, pin_cs, pin_sck, pin_mosi;
static uint8_t rx_buf[VENDOR_BRIDGE_CTRL_MAX_LEN];
static uint16_t rx_len;

static bool in_set(uint8_t pin, uint8_t const *set, uint16_t count) {
  for (uint16_t i = 0; i < count; i++) {
    if (set[i] == pin) return true;
  }
  return false;
}

static void claim_pins(void) {
  gpio_set_function(pin_miso, GPIO_FUNC_SPI);
  gpio_set_function(pin_sck, GPIO_FUNC_SPI);
  gpio_set_function(pin_mosi, GPIO_FUNC_SPI);

  // CS is plain GPIO output, driven manually around each transfer so one
  // SPI_XFER call can bracket an arbitrary-length transaction.
  gpio_init(pin_cs);
  gpio_set_dir(pin_cs, GPIO_OUT);
  gpio_put(pin_cs, 1);
}

void bridge_spi_init(void) {
  spi_init(spi1, 1000 * 1000);
  pin_miso = BRIDGE_SPI_DEFAULT_MISO;
  pin_cs   = BRIDGE_SPI_DEFAULT_CS;
  pin_sck  = BRIDGE_SPI_DEFAULT_SCK;
  pin_mosi = BRIDGE_SPI_DEFAULT_MOSI;
  claim_pins();
}

bool bridge_spi_set_pins(uint8_t miso, uint8_t cs, uint8_t sck, uint8_t mosi) {
  if (!in_set(miso, MISO_CANDIDATES, sizeof(MISO_CANDIDATES))) return false;
  if (!in_set(cs, CS_CANDIDATES, sizeof(CS_CANDIDATES))) return false;
  if (!in_set(sck, SCK_CANDIDATES, sizeof(SCK_CANDIDATES))) return false;
  if (!in_set(mosi, MOSI_CANDIDATES, sizeof(MOSI_CANDIDATES))) return false;

  pin_miso = miso;
  pin_cs   = cs;
  pin_sck  = sck;
  pin_mosi = mosi;
  claim_pins();
  return true;
}

void bridge_spi_get_pins(uint8_t *miso, uint8_t *cs, uint8_t *sck, uint8_t *mosi) {
  *miso = pin_miso;
  *cs   = pin_cs;
  *sck  = pin_sck;
  *mosi = pin_mosi;
}

bool bridge_spi_configure(bridge_spi_config_t const *cfg) {
  if (cfg->bits < 4 || cfg->bits > 8) return false;
  if (cfg->cpol > 1 || cfg->cpha > 1) return false;

  spi_set_baudrate(spi1, cfg->baudrate_hz);
  spi_set_format(spi1, cfg->bits,
                  cfg->cpol ? SPI_CPOL_1 : SPI_CPOL_0,
                  cfg->cpha ? SPI_CPHA_1 : SPI_CPHA_0,
                  SPI_MSB_FIRST);
  return true;
}

bool bridge_spi_transfer(uint8_t const *tx, uint16_t len) {
  if (len > sizeof(rx_buf)) return false;

  gpio_put(pin_cs, 0);
  int result = spi_write_read_blocking(spi1, tx, rx_buf, len);
  gpio_put(pin_cs, 1);

  if (result < 0) return false;
  rx_len = len;
  return true;
}

uint8_t const *bridge_spi_last_rx(void) {
  return rx_buf;
}

uint16_t bridge_spi_last_rx_len(void) {
  return rx_len;
}

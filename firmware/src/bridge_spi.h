#ifndef BRIDGE_SPI_H_
#define BRIDGE_SPI_H_

#include <stdbool.h>
#include <stdint.h>

// Wire layout for VENDOR_REQUEST_SPI_CONFIG's data stage (little-endian).
typedef struct __attribute__((packed)) {
  uint32_t baudrate_hz;
  uint8_t  cpol; // 0 or 1
  uint8_t  cpha; // 0 or 1
  uint8_t  bits; // data bits per transfer, usually 8
} bridge_spi_config_t;

// Applies the default pins/config (SPI1, see bridge_pins.h) and claims the
// peripheral. Call once at boot.
void bridge_spi_init(void);

// Re-claims SPI1 on the given MISO/CS/SCK/MOSI GPIOs. CS is driven manually
// (not by the peripheral) so a single SPI_XFER can bracket the whole
// transaction. Returns false if any pin isn't a valid SPI1 candidate.
bool bridge_spi_set_pins(uint8_t miso, uint8_t cs, uint8_t sck, uint8_t mosi);
void bridge_spi_get_pins(uint8_t *miso, uint8_t *cs, uint8_t *sck, uint8_t *mosi);

bool bridge_spi_configure(bridge_spi_config_t const *cfg);

// Full-duplex transfer: asserts CS, clocks out tx_len bytes from tx while
// capturing the same number of bytes into the internal rx buffer, deasserts
// CS. Call bridge_spi_last_rx() afterward to fetch the captured bytes.
bool bridge_spi_transfer(uint8_t const *tx, uint16_t len);
uint8_t const *bridge_spi_last_rx(void);
uint16_t bridge_spi_last_rx_len(void);

#endif /* BRIDGE_SPI_H_ */

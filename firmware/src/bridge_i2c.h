#ifndef BRIDGE_I2C_H_
#define BRIDGE_I2C_H_

#include <stdbool.h>
#include <stdint.h>

// Wire layout for VENDOR_REQUEST_I2C_CONFIG's data stage (little-endian).
typedef struct __attribute__((packed)) {
  uint32_t baudrate_hz;
} bridge_i2c_config_t;

// Applies the default pins/config (I2C1, see bridge_pins.h) and claims the
// peripheral. Call once at boot.
void bridge_i2c_init(void);

// Re-claims I2C1 on the given SDA/SCL GPIOs. Returns false if either pin
// isn't a valid I2C1 candidate.
bool bridge_i2c_set_pins(uint8_t sda, uint8_t scl);
void bridge_i2c_get_pins(uint8_t *sda, uint8_t *scl);

bool bridge_i2c_configure(bridge_i2c_config_t const *cfg);

bool bridge_i2c_write(uint8_t addr, uint8_t const *data, uint16_t len);

// Reads len bytes from addr into the internal buffer; fetch with
// bridge_i2c_last_rx() afterward.
bool bridge_i2c_read(uint8_t addr, uint16_t len);
uint8_t const *bridge_i2c_last_rx(void);
uint16_t bridge_i2c_last_rx_len(void);

#endif /* BRIDGE_I2C_H_ */

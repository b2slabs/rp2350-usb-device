#ifndef BRIDGE_PINS_H_
#define BRIDGE_PINS_H_

// Shared pin-configuration IDs for the SPI/I2C/UART bridge. Defaults are
// chosen to be mutually exclusive GPIOs so all three protocols can run
// concurrently out of the box; SET_PINS lets the host remap any of them
// (the host is responsible for avoiding conflicts if it reassigns pins that
// another active protocol is already using).
enum {
  BRIDGE_PROTO_UART = 0,
  BRIDGE_PROTO_I2C  = 1,
  BRIDGE_PROTO_SPI  = 2,
};

#define BRIDGE_UART_DEFAULT_TX  0
#define BRIDGE_UART_DEFAULT_RX  1

#define BRIDGE_I2C_DEFAULT_SDA  2
#define BRIDGE_I2C_DEFAULT_SCL  3

#define BRIDGE_SPI_DEFAULT_MISO 8
#define BRIDGE_SPI_DEFAULT_CS   9
#define BRIDGE_SPI_DEFAULT_SCK  10
#define BRIDGE_SPI_DEFAULT_MOSI 11

#endif /* BRIDGE_PINS_H_ */

#ifndef BRIDGE_UART_H_
#define BRIDGE_UART_H_

#include <stdbool.h>
#include <stdint.h>

// Wire layout for VENDOR_REQUEST_UART_CONFIG's data stage (little-endian).
// parity: 0 = none, 1 = odd, 2 = even.
typedef struct __attribute__((packed)) {
  uint32_t baudrate_hz;
  uint8_t  data_bits;
  uint8_t  stop_bits;
  uint8_t  parity;
} bridge_uart_config_t;

// Applies the default pins/config (UART0, see bridge_pins.h), claims the
// peripheral, and enables the RX interrupt that feeds the internal ring
// buffer. Call once at boot.
void bridge_uart_init(void);

// Re-claims whichever of UART0/UART1 matches the given TX/RX pins (picked by
// which pin pair they belong to) and re-wires the RX interrupt accordingly.
// Returns false if the pins aren't a valid UART TX/RX pair on the same
// instance.
bool bridge_uart_set_pins(uint8_t tx, uint8_t rx);
void bridge_uart_get_pins(uint8_t *tx, uint8_t *rx);

bool bridge_uart_configure(bridge_uart_config_t const *cfg);

// Pumps bytes between the UART and the vendor interface's bulk endpoints:
// drains the host's bulk OUT data to the UART TX, and pushes bytes received
// on the UART RX (buffered by the IRQ handler) out over bulk IN. Call from
// the main loop alongside tud_task().
void bridge_uart_task(void);

#endif /* BRIDGE_UART_H_ */

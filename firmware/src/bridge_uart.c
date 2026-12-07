#include "bridge_pins.h"
#include "bridge_uart.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/uart.h"
#include "tusb.h"

// UART0/UART1's valid alternate-function candidates on RP2350 (same mux
// layout as RP2040). TX/RX pairs within the same row share an instance.
static uint8_t const UART0_TX_CANDIDATES[] = {0, 12, 16, 28};
static uint8_t const UART0_RX_CANDIDATES[] = {1, 13, 17, 29};
static uint8_t const UART1_TX_CANDIDATES[] = {4, 8, 20, 24};
static uint8_t const UART1_RX_CANDIDATES[] = {5, 9, 21, 25};

#define RX_RING_SIZE 256

static uart_inst_t *current_uart;
static uint current_irq;
static uint current_baud = 115200;
static uint8_t pin_tx, pin_rx;

static volatile uint8_t rx_ring[RX_RING_SIZE];
static volatile uint16_t rx_head; // next slot to write (ISR)
static volatile uint16_t rx_tail; // next slot to read (task)

static bool in_set(uint8_t pin, uint8_t const *set, uint16_t count) {
  for (uint16_t i = 0; i < count; i++) {
    if (set[i] == pin) return true;
  }
  return false;
}

static void on_uart_rx(void) {
  while (uart_is_readable(current_uart)) {
    uint8_t byte = uart_getc(current_uart);
    uint16_t next = (rx_head + 1) % RX_RING_SIZE;
    if (next == rx_tail) break; // ring full, drop the byte
    rx_ring[rx_head] = byte;
    rx_head = next;
  }
}

static void claim_pins(void) {
  // Tear down the previous instance's IRQ before switching, in case
  // set_pins moves us from UART0 to UART1 or back.
  if (current_uart != NULL) {
    uart_set_irq_enables(current_uart, false, false);
    irq_set_enabled(current_irq, false);
  }

  current_uart = in_set(pin_tx, UART0_TX_CANDIDATES, sizeof(UART0_TX_CANDIDATES)) ? uart0 : uart1;
  current_irq  = (current_uart == uart0) ? UART0_IRQ : UART1_IRQ;

  gpio_set_function(pin_tx, GPIO_FUNC_UART);
  gpio_set_function(pin_rx, GPIO_FUNC_UART);

  irq_set_exclusive_handler(current_irq, on_uart_rx);
  irq_set_enabled(current_irq, true);
  uart_set_irq_enables(current_uart, /* rx */ true, /* tx */ false);
}

void bridge_uart_init(void) {
  pin_tx = BRIDGE_UART_DEFAULT_TX;
  pin_rx = BRIDGE_UART_DEFAULT_RX;

  uart_init(uart0, 115200);
  claim_pins();
}

bool bridge_uart_set_pins(uint8_t tx, uint8_t rx) {
  bool is_uart0 = in_set(tx, UART0_TX_CANDIDATES, sizeof(UART0_TX_CANDIDATES)) &&
                  in_set(rx, UART0_RX_CANDIDATES, sizeof(UART0_RX_CANDIDATES));
  bool is_uart1 = in_set(tx, UART1_TX_CANDIDATES, sizeof(UART1_TX_CANDIDATES)) &&
                  in_set(rx, UART1_RX_CANDIDATES, sizeof(UART1_RX_CANDIDATES));
  if (!is_uart0 && !is_uart1) return false;

  uart_inst_t *target = is_uart0 ? uart0 : uart1;
  if (target != current_uart) {
    uart_init(target, current_baud);
  }

  pin_tx = tx;
  pin_rx = rx;
  claim_pins();

  rx_head = rx_tail = 0; // pin change implies a new wire, old buffered bytes are stale
  return true;
}

void bridge_uart_get_pins(uint8_t *tx, uint8_t *rx) {
  *tx = pin_tx;
  *rx = pin_rx;
}

bool bridge_uart_configure(bridge_uart_config_t const *cfg) {
  if (cfg->data_bits < 5 || cfg->data_bits > 8) return false;
  if (cfg->stop_bits != 1 && cfg->stop_bits != 2) return false;
  if (cfg->parity > 2) return false;

  current_baud = uart_set_baudrate(current_uart, cfg->baudrate_hz);

  uart_parity_t parity = (cfg->parity == 1) ? UART_PARITY_ODD
                        : (cfg->parity == 2) ? UART_PARITY_EVEN
                                             : UART_PARITY_NONE;
  uart_set_format(current_uart, cfg->data_bits, cfg->stop_bits, parity);
  return true;
}

void bridge_uart_task(void) {
  // Host -> UART: drain whatever the browser sent over bulk OUT.
  while (tud_vendor_available()) {
    uint8_t buf[64];
    uint32_t count = tud_vendor_read(buf, sizeof(buf));
    uart_write_blocking(current_uart, buf, count);
  }

  // UART -> host: flush the RX ring buffer out over bulk IN.
  while (rx_tail != rx_head && tud_vendor_write_available() > 0) {
    uint8_t buf[64];
    uint32_t count = 0;
    while (rx_tail != rx_head && count < sizeof(buf)) {
      buf[count++] = rx_ring[rx_tail];
      rx_tail = (rx_tail + 1) % RX_RING_SIZE;
    }
    tud_vendor_write(buf, count);
  }
  tud_vendor_write_flush();
}

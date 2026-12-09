// Talks to the RP2350 vendor USB device's SPI/I2C/UART bridge over WebUSB.
//
// Protocol (see firmware/src/usb_descriptors.h):
//   0x20 SET_PINS    <- wIndex: protocol (0=UART,1=I2C,2=SPI), data: pin bytes
//   0x21 GET_PINS    -> wIndex: protocol, data: pin bytes
//   0x22 SPI_CONFIG  <- {baudrate_hz u32, cpol u8, cpha u8, bits u8}
//   0x23 SPI_XFER    OUT: tx bytes (latches + clocks); IN: rx bytes from that transfer
//   0x24 I2C_CONFIG  <- {baudrate_hz u32}
//   0x25 I2C_WRITE   <- wValue: addr, data: bytes
//   0x26 I2C_READ    <- wValue: addr; -> wLength bytes
//   0x27 UART_CONFIG <- {baudrate_hz u32, data_bits u8, stop_bits u8, parity u8}
// UART data itself flows over the vendor interface's bulk endpoint (1).

const USB_VENDOR_ID = 0xcafe;
const USB_PRODUCT_ID = 0x4011;

const BRIDGE_PROTO_UART = 0;
const BRIDGE_PROTO_I2C = 1;
const BRIDGE_PROTO_SPI = 2;

const VENDOR_REQUEST_SET_PINS = 0x20;
const VENDOR_REQUEST_SPI_CONFIG = 0x22;
const VENDOR_REQUEST_SPI_XFER = 0x23;
const VENDOR_REQUEST_I2C_CONFIG = 0x24;
const VENDOR_REQUEST_I2C_WRITE = 0x25;
const VENDOR_REQUEST_I2C_READ = 0x26;
const VENDOR_REQUEST_UART_CONFIG = 0x27;

const UART_BULK_ENDPOINT = 1;
const UART_POLL_INTERVAL_MS = 200;

const connectBtn = document.getElementById('connect-btn');
const statusEl = document.getElementById('status');

let device = null;
let uartPollTimer = null;

function setStatus(text) {
  statusEl.textContent = text;
}

function parseHexBytes(text) {
  const parts = text.trim().split(/\s+/).filter((s) => s.length > 0);
  return new Uint8Array(parts.map((p) => parseInt(p, 16)));
}

function bytesToHex(bytes) {
  return Array.from(bytes)
    .map((b) => b.toString(16).padStart(2, '0'))
    .join(' ');
}

function logLine(logElId, text) {
  const el = document.getElementById(logElId);
  const time = new Date().toLocaleTimeString();
  el.textContent += `[${time}] ${text}\n`;
  el.scrollTop = el.scrollHeight;
}

function setControlsEnabled(enabled) {
  document.querySelectorAll('button').forEach((btn) => {
    if (btn.id !== 'connect-btn' && btn.id !== 'uart-clear-log-btn') {
      btn.disabled = !enabled;
    }
  });
}

function onConnected() {
  window.rp2350ActiveDevice = device;
  setStatus(`Connected to ${device.productName || 'device'}.`);
  connectBtn.textContent = 'Disconnect';
  setControlsEnabled(true);

  uartPollTimer = setInterval(pollUartRx, UART_POLL_INTERVAL_MS);
}

async function connect() {
  if (!('usb' in navigator)) {
    setStatus('WebUSB is not available in this browser. Use Chrome or Edge.');
    return;
  }

  try {
    device = await navigator.usb.requestDevice({
      filters: [{ vendorId: USB_VENDOR_ID, productId: USB_PRODUCT_ID }],
    });

    await rp2350OpenAndClaim(device);
    rp2350MarkConnected();
    onConnected();
  } catch (err) {
    setStatus(`Connection failed: ${err.message}`);
  }
}

async function disconnect() {
  rp2350ClearConnected();
  window.rp2350ActiveDevice = null;
  if (uartPollTimer) {
    clearInterval(uartPollTimer);
    uartPollTimer = null;
  }
  if (device) {
    try {
      await device.close();
    } catch (err) {
      // already closed/disconnected, nothing to do
    }
    device = null;
  }
  setStatus('Not connected.');
  connectBtn.textContent = 'Connect to device';
  setControlsEnabled(false);
}

(async function tryRestoreConnection() {
  const restored = await rp2350TryAutoConnect(USB_VENDOR_ID, USB_PRODUCT_ID);
  if (restored) {
    device = restored;
    onConnected();
  }
})();

connectBtn.addEventListener('click', () => {
  if (device) {
    disconnect();
  } else {
    connect();
  }
});

// ---- Tabs ----

document.querySelectorAll('.protocol-nav button').forEach((tabBtn) => {
  tabBtn.addEventListener('click', () => {
    document.querySelectorAll('.protocol-nav button').forEach((b) => b.setAttribute('aria-selected', 'false'));
    tabBtn.setAttribute('aria-selected', 'true');
    document.querySelectorAll('.panel').forEach((p) => { p.hidden = true; });
    document.querySelectorAll(`.panel[data-protocol="${tabBtn.dataset.tab}"]`).forEach((p) => { p.hidden = false; });
  });
});

// ---- SPI ----

document.getElementById('spi-save-btn').addEventListener('click', async () => {
  try {
    const pins = new Uint8Array([
      Number(document.getElementById('spi-miso').value),
      Number(document.getElementById('spi-cs').value),
      Number(document.getElementById('spi-sck').value),
      Number(document.getElementById('spi-mosi').value),
    ]);
    await device.controlTransferOut(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_SET_PINS, value: 0, index: BRIDGE_PROTO_SPI },
      pins,
    );

    const buf = new ArrayBuffer(7);
    const view = new DataView(buf);
    view.setUint32(0, Number(document.getElementById('spi-baud').value), true);
    view.setUint8(4, Number(document.getElementById('spi-cpol').value));
    view.setUint8(5, Number(document.getElementById('spi-cpha').value));
    view.setUint8(6, Number(document.getElementById('spi-bits').value));

    await device.controlTransferOut(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_SPI_CONFIG, value: 0, index: 0 },
      buf,
    );
    setStatus('SPI pins and config saved.');
  } catch (err) {
    setStatus(`SPI save failed: ${err.message}`);
  }
});

document.getElementById('spi-xfer-btn').addEventListener('click', async () => {
  try {
    const tx = parseHexBytes(document.getElementById('spi-tx').value);

    await device.controlTransferOut(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_SPI_XFER, value: 0, index: 0 },
      tx,
    );

    const result = await device.controlTransferIn(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_SPI_XFER, value: 0, index: 0 },
      tx.length,
    );
    if (result.status !== 'ok') throw new Error('SPI_XFER read failed');
    const rx = new Uint8Array(result.data.buffer);
    logLine('spi-log', `TX ${bytesToHex(tx)}  ->  RX ${bytesToHex(rx)}`);
  } catch (err) {
    logLine('spi-log', `error: ${err.message}`);
    setStatus(`SPI transfer failed: ${err.message}`);
  }
});

document.getElementById('spi-clear-log-btn').addEventListener('click', () => {
  document.getElementById('spi-log').textContent = '';
});

// ---- I2C ----

document.getElementById('i2c-save-btn').addEventListener('click', async () => {
  try {
    const pins = new Uint8Array([
      Number(document.getElementById('i2c-sda').value),
      Number(document.getElementById('i2c-scl').value),
    ]);
    await device.controlTransferOut(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_SET_PINS, value: 0, index: BRIDGE_PROTO_I2C },
      pins,
    );

    const buf = new ArrayBuffer(4);
    new DataView(buf).setUint32(0, Number(document.getElementById('i2c-baud').value), true);

    await device.controlTransferOut(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_I2C_CONFIG, value: 0, index: 0 },
      buf,
    );
    setStatus('I2C pins and config saved.');
  } catch (err) {
    setStatus(`I2C save failed: ${err.message}`);
  }
});

document.getElementById('i2c-write-btn').addEventListener('click', async () => {
  const addr = parseInt(document.getElementById('i2c-write-addr').value, 16);
  const data = parseHexBytes(document.getElementById('i2c-write-data').value);

  try {
    await device.controlTransferOut(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_I2C_WRITE, value: addr, index: 0 },
      data,
    );
    logLine('i2c-log', `WRITE addr=0x${addr.toString(16)}  ${bytesToHex(data)}  -> ok`);
  } catch (err) {
    logLine('i2c-log', `WRITE addr=0x${addr.toString(16)}  error: ${err.message}`);
    setStatus(`I2C write failed: ${err.message}`);
  }
});

document.getElementById('i2c-read-btn').addEventListener('click', async () => {
  const addr = parseInt(document.getElementById('i2c-read-addr').value, 16);
  const len = Number(document.getElementById('i2c-read-len').value);

  try {
    const result = await device.controlTransferIn(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_I2C_READ, value: addr, index: 0 },
      len,
    );
    if (result.status !== 'ok') throw new Error('I2C_READ failed');
    const rx = new Uint8Array(result.data.buffer);
    logLine('i2c-log', `READ addr=0x${addr.toString(16)} len=${len}  -> ${bytesToHex(rx)}`);
  } catch (err) {
    logLine('i2c-log', `READ addr=0x${addr.toString(16)} len=${len}  error: ${err.message}`);
    setStatus(`I2C read failed: ${err.message}`);
  }
});

document.getElementById('i2c-clear-log-btn').addEventListener('click', () => {
  document.getElementById('i2c-log').textContent = '';
});

// ---- UART ----

document.getElementById('uart-save-btn').addEventListener('click', async () => {
  try {
    const pins = new Uint8Array([
      Number(document.getElementById('uart-tx').value),
      Number(document.getElementById('uart-rx').value),
    ]);
    await device.controlTransferOut(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_SET_PINS, value: 0, index: BRIDGE_PROTO_UART },
      pins,
    );

    const buf = new ArrayBuffer(7);
    const view = new DataView(buf);
    view.setUint32(0, Number(document.getElementById('uart-baud').value), true);
    view.setUint8(4, Number(document.getElementById('uart-data-bits').value));
    view.setUint8(5, Number(document.getElementById('uart-stop-bits').value));
    view.setUint8(6, Number(document.getElementById('uart-parity').value));

    await device.controlTransferOut(
      { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_UART_CONFIG, value: 0, index: 0 },
      buf,
    );
    setStatus('UART pins and config saved.');
  } catch (err) {
    setStatus(`UART save failed: ${err.message}`);
  }
});

document.getElementById('uart-send-btn').addEventListener('click', async () => {
  const text = document.getElementById('uart-send-text').value;
  try {
    await device.transferOut(UART_BULK_ENDPOINT, new TextEncoder().encode(text));
    logLine('uart-log', `> ${text}`);
  } catch (err) {
    logLine('uart-log', `> ${text}  error: ${err.message}`);
    setStatus(`UART send failed: ${err.message}`);
  }
});

document.getElementById('uart-clear-log-btn').addEventListener('click', () => {
  document.getElementById('uart-log').textContent = '';
});

async function pollUartRx() {
  if (!device) return;
  try {
    const result = await device.transferIn(UART_BULK_ENDPOINT, 64);
    if (result.status === 'ok' && result.data.byteLength > 0) {
      const text = new TextDecoder().decode(result.data.buffer);
      logLine('uart-log', `< ${text}`);
    }
  } catch (err) {
    // transferIn against a bulk IN endpoint with nothing available can
    // reasonably time out/stall depending on the backend; ignore and retry
    // on the next poll rather than tearing down the connection.
  }
}

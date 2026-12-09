// Talks to the RP2350 vendor USB device over WebUSB.
//
// Protocol (plain control transfers, see firmware/src/usb_descriptors.h):
//   bRequest 0x10 (GET_TEMP)   -> 4 bytes, little-endian float32, degrees C
//   bRequest 0x11 (GET_RANDOM) -> wLength bytes (capped at 64) of random data
//   bRequest 0x12 (SET_LED)    <- wValue: 0 or 1, sets onboard LED

const USB_VENDOR_ID = 0xcafe;
const USB_PRODUCT_ID = 0x4011;

const VENDOR_REQUEST_GET_TEMP = 0x10;
const VENDOR_REQUEST_GET_RANDOM = 0x11;
const VENDOR_REQUEST_SET_LED = 0x12;
const RANDOM_BYTE_COUNT = 16;
const POLL_INTERVAL_MS = 500;

const connectBtn = document.getElementById('connect-btn');
const statusEl = document.getElementById('status');
const tempEl = document.getElementById('temp-value');
const randomEl = document.getElementById('random-value');
const ledToggleBtn = document.getElementById('led-toggle-btn');

let device = null;
let pollTimer = null;
let ledOn = false;

function setStatus(text) {
  statusEl.textContent = text;
}

function onConnected() {
  window.rp2350ActiveDevice = device;
  setStatus(`Connected to ${device.productName || 'device'}.`);
  connectBtn.textContent = 'Disconnect';
  ledToggleBtn.disabled = false;

  pollTimer = setInterval(pollDevice, POLL_INTERVAL_MS);
  pollDevice();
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
  if (pollTimer) {
    clearInterval(pollTimer);
    pollTimer = null;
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
  tempEl.textContent = '–';
  randomEl.textContent = '–';
  ledToggleBtn.disabled = true;
  ledOn = false;
  ledToggleBtn.textContent = 'Turn LED on';
}

(async function tryRestoreConnection() {
  const restored = await rp2350TryAutoConnect(USB_VENDOR_ID, USB_PRODUCT_ID);
  if (restored) {
    device = restored;
    onConnected();
  }
})();

async function pollDevice() {
  if (!device) return;

  try {
    const temp = await getTemperature();
    tempEl.textContent = temp.toFixed(2);

    const random = await getRandomBytes(RANDOM_BYTE_COUNT);
    randomEl.textContent = bytesToHex(random);
  } catch (err) {
    setStatus(`Lost connection: ${err.message}`);
    await disconnect();
  }
}

async function getTemperature() {
  const result = await device.controlTransferIn(
    { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_GET_TEMP, value: 0, index: 0 },
    4,
  );
  if (result.status !== 'ok') throw new Error('GET_TEMP transfer failed');
  return result.data.getFloat32(0, /* littleEndian */ true);
}

async function getRandomBytes(count) {
  const result = await device.controlTransferIn(
    { requestType: 'vendor', recipient: 'device', request: VENDOR_REQUEST_GET_RANDOM, value: 0, index: 0 },
    count,
  );
  if (result.status !== 'ok') throw new Error('GET_RANDOM transfer failed');
  return new Uint8Array(result.data.buffer);
}

async function setLed(on) {
  await device.controlTransferOut({
    requestType: 'vendor',
    recipient: 'device',
    request: VENDOR_REQUEST_SET_LED,
    value: on ? 1 : 0,
    index: 0,
  });
}

function bytesToHex(bytes) {
  return Array.from(bytes)
    .map((b) => b.toString(16).padStart(2, '0'))
    .join(' ');
}

connectBtn.addEventListener('click', () => {
  if (device) {
    disconnect();
  } else {
    connect();
  }
});

ledToggleBtn.addEventListener('click', async () => {
  if (!device) return;

  try {
    const next = !ledOn;
    await setLed(next);
    ledOn = next;
    ledToggleBtn.textContent = ledOn ? 'Turn LED off' : 'Turn LED on';
  } catch (err) {
    setStatus(`SET_LED failed: ${err.message}`);
  }
});

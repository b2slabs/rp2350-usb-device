// Shared WebUSB auto-reconnect helper for the device demo and bridge pages.
//
// navigator.usb.requestDevice() needs a user gesture and shows a device
// picker every time, but once the user has granted access to a device,
// navigator.usb.getDevices() returns it without a picker and open()/
// claimInterface() need no gesture. We layer an 8-hour cache in
// localStorage on top of that so visiting/refreshing/navigating within this
// site reconnects silently, without re-prompting, for 8 hours after the
// last successful connect.
const RP2350_CONNECT_CACHE_KEY = 'rp2350-usb-connected-at';
const RP2350_CONNECT_CACHE_MS = 8 * 60 * 60 * 1000;

function rp2350MarkConnected() {
  localStorage.setItem(RP2350_CONNECT_CACHE_KEY, String(Date.now()));
}

function rp2350ClearConnected() {
  localStorage.removeItem(RP2350_CONNECT_CACHE_KEY);
}

function rp2350HasFreshConnectCache() {
  const raw = localStorage.getItem(RP2350_CONNECT_CACHE_KEY);
  if (!raw) return false;
  return Date.now() - Number(raw) < RP2350_CONNECT_CACHE_MS;
}

async function rp2350OpenAndClaim(device) {
  await device.open();
  if (device.configuration === null) {
    await device.selectConfiguration(1);
  }
  await device.claimInterface(0);
}

// Silently reopens a previously-authorized device if we're within the
// 8-hour cache window. Returns the opened device, or null if there's
// nothing to restore (no cache, no matching device, or opening failed).
async function rp2350TryAutoConnect(vendorId, productId) {
  if (!('usb' in navigator)) return null;
  if (!rp2350HasFreshConnectCache()) return null;

  const devices = await navigator.usb.getDevices();
  const device = devices.find((d) => d.vendorId === vendorId && d.productId === productId);
  if (!device) return null;

  try {
    await rp2350OpenAndClaim(device);
    rp2350MarkConnected();
    return device;
  } catch (err) {
    return null;
  }
}

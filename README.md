# RP2350 USB Vendor Device + WebUSB Demo

A Raspberry Pi Pico 2 (RP2350) exposes itself as a custom USB "vendor class" device with a few
commands: read the on-die temperature sensor, get N bytes from the hardware RNG, and toggle the
onboard LED. A static site on GitHub Pages talks to it directly from the browser over
[WebUSB](https://developer.chrome.com/docs/capabilities/build-for-webusb) — no backend, no driver
install.

Live site: https://b2slabs.github.io/rp2350-usb-device/

## Layout

- `firmware/` — Pico SDK + TinyUSB firmware (C)
- `docs/` — the GitHub Pages site (served from `main` → `/docs`)
- `flake.nix` — Nix dev shell with the ARM toolchain, CMake, and `picotool`
- `99-rp2350-webusb.rules` — Linux udev rule so Chrome can open the device without root

## Building and flashing the firmware

The `pico-sdk` (with its `tinyusb` submodule) is vendored as a git submodule under
`firmware/lib/pico-sdk`. After cloning this repo:

```sh
git submodule update --init --recursive firmware/lib/pico-sdk
cd firmware/lib/pico-sdk && git submodule update --init lib/tinyusb && cd -
```

Enter the dev shell (provides `arm-none-eabi-gcc`, `cmake`, `picotool`):

```sh
nix develop
```

Build:

```sh
cd firmware
mkdir -p build && cd build
cmake -DPICO_BOARD=pico2 -DCMAKE_BUILD_TYPE=Release ..
cmake --build . -j$(nproc)
```

This produces `rp2350_usb_vendor_device.uf2`. Flash it with `picotool` — no BOOTSEL drag-and-drop
needed, it'll reset the board into BOOTSEL mode itself:

```sh
picotool load -f -x rp2350_usb_vendor_device.uf2
```

(`-f` forces the board into BOOTSEL mode if it's currently running firmware; `-x` resets and runs
the new firmware immediately after loading.)

## Running the site locally

Linux needs a one-time udev rule so Chrome can open the USB device without root.

On NixOS, add this to your system config (e.g. `/etc/nixos/configuration.nix`) — inlined directly
rather than referencing this repo's path, so it keeps working even if this checkout moves or is
deleted:

```nix
services.udev.extraRules = ''
  SUBSYSTEMS=="usb", ATTRS{idVendor}=="2e8a", TAG+="uaccess"
  SUBSYSTEMS=="usb", ATTRS{idVendor}=="cafe", TAG+="uaccess"
'';
```

then `sudo nixos-rebuild switch`.

On a non-NixOS Linux install, copy the equivalent rule file instead:

```sh
sudo cp 99-rp2350-webusb.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger   # or just unplug/replug the board
```

Then, with the board plugged in and flashed:

```sh
cd docs
python3 -m http.server
```

Open `http://localhost:8000` in Chrome or Edge (WebUSB requires a Chromium-based browser, and
either HTTPS or localhost — both GitHub Pages and this local server qualify), click **Connect to
device**, and pick the device from the browser's picker.

## USB protocol

Vendor-class control transfers, defined in `firmware/src/usb_descriptors.h`:

| bRequest | Name        | Direction | Data                                              |
|----------|-------------|-----------|----------------------------------------------------|
| `0x10`   | GET_TEMP    | IN        | 4 bytes, little-endian `float32`, degrees Celsius |
| `0x11`   | GET_RANDOM  | IN        | `wLength` bytes (capped at 64) from the hardware RNG |
| `0x12`   | SET_LED     | OUT       | none; `wValue` is 0 (off) or 1 (on) |

`0x01`/`0x02` are reserved by the WebUSB landing-page and Microsoft OS 2.0 descriptor requests that
the browser/Windows issue automatically.

## Notes

- VID/PID (`0xCafe`/`0x4011`) use TinyUSB's own placeholder VID for homebrew devices — fine for
  personal/learning use, but a real product needs a registered VID (e.g. from
  [pid.codes](https://pid.codes/)).
- The firmware includes a Microsoft OS 2.0 descriptor so it also binds `WinUSB` driverlessly on
  Windows, even though it isn't needed on Linux.

# RP2350 USB Vendor Device + WebUSB Demo

A Raspberry Pi Pico 2 (RP2350) exposes itself as a custom USB "vendor class" device with a few
commands: read the on-die temperature sensor, get N bytes from the hardware RNG, toggle the
onboard LED, and bridge SPI/I2C/UART out to external hardware. A static site on GitHub Pages talks
to it directly from the browser over
[WebUSB](https://developer.chrome.com/docs/capabilities/build-for-webusb) — no backend, no driver
install.

Live site: https://b2slabs.github.io/rp2350-usb-device/

## Layout

- `firmware/` — Pico SDK + TinyUSB firmware (C); `bridge_spi.c`/`bridge_i2c.c`/`bridge_uart.c` are
  the SPI/I2C/UART bridge modules
- `docs/` — the GitHub Pages site (served from `main` → `/docs`): `index.html` is a landing page
  linking to `device.html` (temperature/random/LED, driven by `app.js`) and `bridge.html`
  (SPI/I2C/UART, driven by `bridge.js`)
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
  SUBSYSTEMS=="usb", ATTRS{idVendor}=="2e8a", GROUP="plugdev", MODE="0660"
  SUBSYSTEMS=="usb", ATTRS{idVendor}=="cafe", GROUP="plugdev", MODE="0660"
'';
users.groups.plugdev = {};
```

add `"plugdev"` to your user's `extraGroups`, then `sudo nixos-rebuild switch` and log out/in.

On a non-NixOS Linux install, copy the equivalent rule file instead:

```sh
sudo cp 99-rp2350-webusb.rules /etc/udev/rules.d/
sudo usermod -aG plugdev $USER   # then log out/in
sudo udevadm control --reload-rules && sudo udevadm trigger   # or just unplug/replug the board
```

Then, with the board plugged in and flashed:

```sh
cd docs
python3 -m http.server
```

Open `http://localhost:8000` in Chrome or Edge (WebUSB requires a Chromium-based browser, and
either HTTPS or localhost — both GitHub Pages and this local server qualify). The landing page
links to `device.html` (temperature/random/LED) and `bridge.html` (SPI/I2C/UART); each has its own
**Connect to device** button and claims the device independently, since WebUSB connections don't
persist across page loads.

## USB protocol

Vendor-class control transfers, defined in `firmware/src/usb_descriptors.h`:

| bRequest | Name         | Direction | Data                                                 |
|----------|--------------|-----------|-------------------------------------------------------|
| `0x10`   | GET_TEMP     | IN        | 4 bytes, little-endian `float32`, degrees Celsius |
| `0x11`   | GET_RANDOM   | IN        | `wLength` bytes (capped at 64) from the hardware RNG |
| `0x12`   | SET_LED      | OUT       | none; `wValue` is 0 (off) or 1 (on) |
| `0x20`   | SET_PINS     | OUT       | pin bytes; `wIndex` selects protocol (0=UART, 1=I2C, 2=SPI) |
| `0x21`   | GET_PINS     | IN        | pin bytes; `wIndex` selects protocol |
| `0x22`   | SPI_CONFIG   | OUT       | `{baudrate_hz u32, cpol u8, cpha u8, bits u8}` |
| `0x23`   | SPI_XFER     | OUT/IN    | OUT: tx bytes (clocks the transfer); IN: rx bytes from that transfer |
| `0x24`   | I2C_CONFIG   | OUT       | `{baudrate_hz u32}` |
| `0x25`   | I2C_WRITE    | OUT       | bytes to write; `wValue` is the 7-bit address |
| `0x26`   | I2C_READ     | IN        | `wLength` bytes read; `wValue` is the 7-bit address |
| `0x27`   | UART_CONFIG  | OUT       | `{baudrate_hz u32, data_bits u8, stop_bits u8, parity u8}` (0/1/2 = none/odd/even) |

`0x01`/`0x02` are reserved by the WebUSB landing-page and Microsoft OS 2.0 descriptor requests that
the browser/Windows issue automatically.

UART TX/RX bytes themselves (as opposed to its config) flow over the vendor interface's bulk
endpoint (endpoint 1) rather than control transfers, since UART is asynchronous streaming rather
than request/response — see `bridge_uart.c` and `docs/bridge.js`.

### Bridge pin defaults

Pins are reconfigurable via `SET_PINS`/`GET_PINS`, but default to a mutually-exclusive set so all
three protocols can run concurrently out of the box (see `firmware/src/bridge_pins.h`):

| Protocol | Pins |
|----------|------|
| UART0    | TX=GPIO0, RX=GPIO1 |
| I2C1     | SDA=GPIO2, SCL=GPIO3 |
| SPI1     | MISO=GPIO8, CS=GPIO9, SCK=GPIO10, MOSI=GPIO11 |

Reassigning pins only validates that each pin is a legal alternate-function candidate for that
protocol's peripheral (RP2350 keeps RP2040's GPIO mux layout) — it's on the caller to avoid
reassigning a pin that another active protocol is still using.

## Notes

- VID/PID (`0xCafe`/`0x4011`) use TinyUSB's own placeholder VID for homebrew devices — fine for
  personal/learning use, but a real product needs a registered VID (e.g. from
  [pid.codes](https://pid.codes/)).
- The firmware includes a Microsoft OS 2.0 descriptor so it also binds `WinUSB` driverlessly on
  Windows, even though it isn't needed on Linux.

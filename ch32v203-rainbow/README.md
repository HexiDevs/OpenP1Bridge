# CH32V203 PA3 PWM test + USB-C reflash

A deliberately small CH32V203 project. **The current app is a plain PWM
test, not a WS2812 driver:**

- **1 kHz PWM blink on PA3** (TIM2_CH4): 50% duty for 500 ms, 0% for 500 ms
- **USB-C reflash without BOOT0** after the first flash
- one `make`, one Python flasher, one optional browser flasher

The original WS2812B PWM+DMA driver is kept in `app/ws2812_reference/` but
is **not compiled**. A WS2812B will not light from the plain 1 kHz PWM test
signal; use a normal LED or a scope to check PA3/TIM2_CH4 first.

The first flash still uses the factory WCH USB bootloader (BOOT0=1). After
that, the app can reboot itself into a tiny resident USB bootloader, so
updates are just `make flash` (or `tools/webflasher.html`) over USB-C.

## Hardware

| Signal | CH32V203 pin | Notes |
| --- | --- | --- |
| PA3 PWM test | **PA3** | 1 kHz PWM; for a normal LED use PA3 -> 330R -> LED -> GND |
| WS2812B DIN (reference driver) | **PA3** | 3.3 V data usually works; use a level shifter if your LED is unhappy |
| WS2812B VCC | 5 V | common ground with the MCU |
| WS2812B GND | GND | |
| USB D+ / D- | PA12 / PA11 | normally already wired to the USB-C connector |

Default target: **CH32V203C8T6** (64 KiB flash / 20 KiB RAM, 8 MHz HSE).
Most BluePill+ style boards match this. Other packages work too; see
[Other chips](#other-chips).

## Build

```sh
# Debian/Ubuntu
sudo apt install build-essential gcc-riscv64-unknown-elf libnewlib-dev \
                 python3-pip libusb-1.0-0-dev pkg-config
python3 -m pip install -r tools/requirements.txt

make            # clones ch32fun on first run, builds bootloader + app + factory.bin/.hex
make test       # optional: host-side flasher/protocol check, no hardware
```

Outputs:

- `bootloader/bootloader.bin` — resident USB bootloader
- `app/app.bin` — rainbow application
- `factory.bin` — bootloader + metadata + app, raw binary at `0x08000000`
- `factory.hex` — the same image as 0-based Intel HEX (WCHISPTool-friendly)

## First flash (once, needs BOOT0)

The CH32V203 ROM bootloader is only reachable with **BOOT0=1, BOOT1=0** at
reset. On most boards: hold the BOOT button, tap RESET, release BOOT. The
chip then appears as USB `4348:55e0`.

### Windows: WCHISPTool (recommended)

1. Download and install WCHISPTool from WCH:
   <https://www.wch.cn/downloads/wchisptool_setup_exe.html>
   (the installer also installs the USB driver).
2. Set **BOOT0=1, BOOT1=0**, plug in USB-C.
3. In WCHISPTool choose **CH32V20x / CH32V203 / USB**.
4. Load **`factory.bin`** with start address `0x08000000` (most reliable),
   or **`factory.hex`** (0-based, addresses embedded).
5. Click **Download**.
6. Set **BOOT0=0**, power-cycle.

If WCHISPTool says **"failed to trans hex to bin"**, use `factory.bin` and
set the start address to `0x08000000`. Some WCHISPTool versions reject HEX
files with `0x08000000` extended-address records; this project's
`factory.hex` is generated 0-based to avoid that.

### Windows / macOS / Linux: wchisp

Download the Windows binary from the release page:

<https://github.com/ch32-rs/wchisp/releases/download/v0.3.0/wchisp-v0.3.0-win-x64.zip>

```bat
wchisp.exe flash factory.bin
REM or, if you prefer HEX:
wchisp.exe flash factory.hex
```

If Windows complains about a missing VC runtime, install the Microsoft
Visual C++ redistributable. If `wchisp` cannot open the device, install
WCHISPTool once (for the official driver) or bind WinUSB with Zadig.

The rainbow should start about one second after power-up.

> The one-second delay is the bootloader's "catch a host" window. If no
> host connects, it jumps straight to the app.

## Update over USB-C (no BOOT0)

### Browser flasher (Web Serial)

After the first flash, `tools/webflasher.html` can update `app.bin` from
Chrome or Edge on Windows. It talks to the resident bootloader over the CDC
serial port, so no extra software is needed:

```sh
# from the project root
python3 -m http.server 8000
```

Open <http://localhost:8000/tools/webflasher.html>, select `app/app.bin`, then:

1. If the app is running, click **Reboot app into bootloader** and
   pick the app COM port (`1209:2030`).
2. Click **Connect bootloader & flash** and pick the bootloader COM port
   (`1209:2031`).

The page sends the same `I` / `E` / `W` / `D` protocol as `tools/flash.py`.
It cannot flash `factory.bin`; that first step needs the ROM bootloader.

> Web Serial needs Chrome/Edge and a secure context. `http://localhost` is
> fine. If you changed the USB VID/PID in `funconfig.h`, update the constants
> at the top of the page's script too.

### Command line

```sh
make flash
```

The flasher:

1. finds the running app (USB PID `0x2030`),
2. sends `BOOT`, which makes the app set a backup-register flag and reset,
3. waits for the bootloader (PID `0x2031`),
4. erases and writes `app/app.bin`,
5. writes the "app valid" metadata and boots it.

If the app is already stopped/bricked, the bootloader stays in flashing
mode, so `make flash` still works. If the board is in the one-second boot
window, the flasher uses the bootloader directly.

On Linux, if the ports are not writable, install the optional udev rule:

```sh
sudo cp tools/99-ch32v203-rainbow.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
```

## How it works

Flash layout (64 KiB part):

```
0x08000000  bootloader (max 0x3F00)
0x08003F00  metadata page: magic + app length
0x08004000  app (max 48 KiB)
```

- The bootloader enumerates as USB CDC and speaks a tiny ASCII protocol:
  `I`, `E`, `W <page> <hex>`, `D <len>`, `J`.
- The app links at `0x00004000`. It runs the rainbow and also enumerates as
  USB CDC; the only command is `BOOT`.
- `BOOT` writes `0xB007` to `BKP->DATAR1` and resets. The bootloader sees the
  flag and stays in flashing mode. Backup registers survive a system reset.
- The bootloader runs at **48 MHz** (the CH32V203 fast flash page
  program/erase path is only valid at <= 120 MHz, and 48 MHz is a valid USB
  clock). The app runs at **48 MHz** for the PWM/debug test, same as the
  bootloader. The WS2812 reference driver needs 144 MHz.
- The bootloader only jumps to the app if the metadata magic is present and
  the first app instruction is a valid jump. Metadata is written **after**
  all pages are verified, so an interrupted update stays in the bootloader.
- The bootloader does **not** jump straight into the app after it has used
  USB. It sets a backup-register flag and performs a system reset; on the
  next boot it jumps to the app **before** `usb_cdc_init()`. The app then
  initializes the USB peripheral from a clean reset state.
- `wchisp`/WCHISPTool is only needed for the very first flash. Recovery from
  a bad app is also just `make flash`; recovery from a bad bootloader is the
  BOOT0 factory flash again.

The USB IDs (`0x1209:0x2030` app, `0x1209:0x2031` bootloader) are
placeholders. Change `USB_VID`/`USB_PID` in the two `funconfig.h` files and
the constants in `tools/flash.py` if you have allocated your own IDs.

## PA3 PWM test details

`app/pwm_pa3.c` drives **TIM2_CH4 on PA3** as a plain 1 kHz PWM:

- app clock 48 MHz, APB1 /2 -> TIM2 48 MHz
- PSC 47 -> 1 MHz timer tick
- ARR 999 -> 1 kHz PWM
- duty 500 (50%) for 500 ms, duty 0 for 500 ms

Wire a normal LED for the test:

```
PA3 --- 330R --- LED anode
LED cathode --- GND
```

A scope on PA3 should show a 1 kHz square wave at 50% duty for 500 ms, then
0 V for 500 ms. **A WS2812B will not light from this signal** — it is only a
pin/timer/wiring test.

The original WS2812B driver is in `app/ws2812_reference/`. See its README to
switch back after the hardware is verified.

## USB debug output

The app's USB CDC port also prints a banner and a 1-second heartbeat:

```
CH32V203 PWM test
PA3 = TIM2_CH4, 1 kHz
500 ms 50%, 500 ms 0%
send BOOT to enter USB bootloader
alive 1
alive 2
...
```

Open the app's COM port at **115200 8N1**:

- Windows: PuTTY, Arduino IDE Serial Monitor, or
  `python -m serial.tools.miniterm COM5 115200`
- Linux: `python3 -m serial.tools.miniterm /dev/ttyACM0 115200`
- Find the port with `python -m serial.tools.list_ports -v`; the app is
  `1209:2030`, the bootloader is `1209:2031`.

The bootloader only lives for about one second after reset, then it jumps to
the app. If the terminal opened the bootloader port, close it and open the
app port that appears afterwards.

Close the terminal before using `webflasher.html` or `make flash`; Windows
COM ports are exclusive.


## Other chips

The default build assumes **CH32V203C8T6** (64 KiB flash). For a 32 KiB part
(e.g. C6T6/F6P6), also tell the bootloader the smaller app limit:

```sh
make TARGET_MCU_PACKAGE=CH32V203C6T6 APP_MAX=0x4000
```

For a board without a crystal:

```sh
make USE_HSI=1
```

USB is more reliable with a crystal; use HSI only if you have no choice.

If your crystal is not 8 MHz, just tell the build the crystal frequency. The
app and the bootloader derive their PLL multipliers from it, keeping the app
at 48 MHz for the PWM/debug test (the WS2812 reference driver needs 144 MHz):

```sh
make HSE_VALUE=16000000
```

8/12/16/24 MHz crystals all give integer PLL multipliers for both clocks.
After changing `TARGET_MCU_PACKAGE`, `APP_MAX`, `HSE_VALUE` or `USE_HSI`,
run `make clean` first so both images and linker scripts are rebuilt.

## Proxmox / LXC notes

Do **not** bind-mount a single `/dev/bus/usb/001/00x` node. The CH32V203
re-enumerates when it switches between app and bootloader, so the device
number changes (for example `001/004` -> `001/005`) and the old node goes
stale. Bind the whole usbfs directory instead:

```conf
# /etc/pve/lxc/<id>.conf
lxc.cgroup2.devices.allow: c 189:* rwm
lxc.mount.entry: /dev/bus/usb dev/bus/usb none bind,optional,create=dir
```

Remove the old single-node mount line, then restart the container:

```sh
pct stop <id> && pct start <id>
```

`wchisp` (first flash) needs only this raw USB access.

`make flash` uses a CDC serial port (`/dev/ttyACM*`). The host kernel creates
that on the Proxmox host, not inside the container, and the name changes
during app -> bootloader -> app. The simplest reliable option is to run the
flasher on the host:

```sh
# on the Proxmox host
pct pull <id> /root/OpenP1Bridge-1/ch32v203-rainbow/app/app.bin /tmp/app.bin
pct pull <id> /root/OpenP1Bridge-1/ch32v203-rainbow/tools/flash.py /tmp/flash.py
apt install python3-serial
python3 /tmp/flash.py /tmp/app.bin
```

If you installed `wchisp` with cargo, it lands in `~/.cargo/bin`; either add
that to `PATH` or call `~/.cargo/bin/wchisp`.

## Troubleshooting

- **No USB device at all** — check PA11/PA12, the USB-C CC resistors, and
  whether the board has an 8 MHz crystal. Try `make USE_HSI=1`.
- **`wchisp` does not see the chip** — BOOT0 must be high *at reset*,
  BOOT1 low, then plug USB-C. Release/reset after flashing.
- **App runs but `make flash` cannot enter the bootloader** — press RESET
  and run `make flash` within one second, or replug USB-C and retry. The
  bootloader stays if the app metadata is invalid.
- **Linux says the port is busy** — ModemManager sometimes probes CDC
  devices. Install the optional udev rule above (it also sets
  `ID_MM_DEVICE_IGNORE`) or temporarily stop ModemManager.
- **PWM test LED shows nothing** — use a normal LED (PA3 -> 330R -> LED ->
  GND) or a scope. A WS2812B will not respond to the 1 kHz PWM test signal.
- **WS2812B shows nothing with the reference driver** — verify 5 V power,
  common ground, that DIN is on PA3, and that the data level is high enough
  for the LED. Some 5 V WS2812B parts want more than 3.3 V on DIN.

## Verified

Built from scratch with `gcc-riscv64-unknown-elf` 10.2 and the pinned
ch32fun commit:

```
bootloader: 5332 B flash / 2276 B RAM  (limit 16128 B)
app:        4708 B flash / 2016 B RAM  (limit 49152 B)
factory.bin: 21092 B
factory.hex: 21092 B, 0-based, round-trip matches factory.bin
make test:  PASS (PTY-simulated bootloader, 19 pages, flash contents match)
tools/webflasher.html: JS syntax check OK (Web Serial needs a browser + board)
```

This verifies the build, flash layout and host protocol. Actual USB
enumeration and PA3 PWM output still need a real CH32V203 board.

The first hardware flash procedure was also verified on a **CH32V203C8T6
(64 KiB)**:

```
wchisp info  -> CH32V203C8T6, 64 KiB, BTVER 02.70
wchisp flash factory.bin -> written, Verify OK, Device reset
```

## Files

```
common/        USB CDC glue, USB descriptors, shared flash protocol
bootloader/    resident USB bootloader
app/           PWM test app; ws2812_reference/ keeps the old driver (not built)
tools/         host flasher, Web Serial flasher, factory image builder,
               linker-script patcher, PTY self-test
```

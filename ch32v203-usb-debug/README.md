# CH32V203 single-image USB debug console

This is the simplest way to get USB debug output without any bootloader
handoff. It is **one firmware image** in flash. It starts directly from reset
at `0x08000000`, initializes USB CDC first, then runs the PA3 PWM test.

No custom bootloader, no metadata, no app offset, no Python flasher.

## Build

```sh
cd ch32v203-usb-debug
make
```

It reuses `../ch32v203-rainbow/third_party/ch32fun/ch32fun`. If that is
missing, run `make -C ../ch32v203-rainbow setup`, or use
`make CH32FUN=/path/to/ch32fun/ch32fun`.

Outputs:

```
firmware.bin   flash at 0x08000000
firmware.hex   0-based Intel HEX
```

## Flash

1. **BOOT0=1, BOOT1=0**, reset/power-cycle.
2. Plug in USB-C. The chip appears as `4348:55e0`.
3. Flash:

WCHISPTool:

- CH32V20x / CH32V203 / USB
- load `firmware.bin`, start address `0x08000000`
- or load `firmware.hex`
- Download

wchisp:

```bat
wchisp.exe flash firmware.bin
```

4. **BOOT0=0**, power-cycle.

This overwrites any old bootloader at `0x08000000`. That is intended.

## Open the USB debug console

The app enumerates as:

```
VID:PID 1209:2032
Product: CH32V203 USB Debug
```

Open that COM port at **115200 8N1** with PuTTY, Arduino Serial Monitor, or:

```bat
python -m serial.tools.miniterm COM5 115200
```

Find it with:

```bat
python -m serial.tools.list_ports -v
```

You should see:

```
CH32V203 USB debug
clock=48000000 Hz reset=0x........
PA3 = TIM2_CH4, 1 kHz PWM
send H for commands
alive 1 duty=500 mode=auto
alive 2 duty=0 mode=auto
...
```

## Commands

| Command | Meaning |
| --- | --- |
| `H` | help |
| `S` | status (duty, mode, beats, reset flags) |
| `D 0..1000` | set PA3 PWM duty manually |
| `A` | resume automatic 1 Hz blink |
| `P` | ping, replies `PONG` |
| `R` | reset the chip |

Use `D 500` to force PA3 to 50% PWM, `D 0` to force it low, `D 1000` to
force it high. This isolates the PA3/TIM2 output from the auto-blink logic.

## Test LED

```
PA3 ---- 330R ---- LED anode
LED cathode ---- GND
```

The auto mode blinks at 1 Hz. A scope on PA3 shows 1 kHz PWM at 50% for
500 ms, then 0 V for 500 ms.

A WS2812B will **not** light from this 1 kHz PWM test signal. This firmware
is for proving PA3/TIM2, the board, and USB debug.

## If the COM port does not appear

This image has no bootloader in front of it, so the app initializes USB from
a real reset. Check:

- BOOT0=0 after flashing.
- Device Manager for VID `1209`, PID `2032`.
- Try a different USB-C cable/port.
- `python -m serial.tools.list_ports -v`.

If the LED responds to `D 500` but the COM port is missing, the USB CDC side
is the problem. If neither the LED nor the COM port works, the app is not
running or the board/power is the problem.

# CH32V203 PA3 PWM blink - simplest version

This is the no-USB, no-bootloader, no-Python version. One C file, one
Makefile, one binary.

- PA3 = TIM2_CH4
- 1 kHz PWM
- 50% duty for 500 ms, then 0% for 500 ms
- normal LED on PA3 blinks at 1 Hz

**A WS2812B will not light from this signal.** Use a normal LED or a scope.

## Build

The Makefile reuses the ch32fun checkout from the advanced project:

```
../ch32v203-rainbow/third_party/ch32fun/ch32fun
```

If that does not exist, either run `make -C ../ch32v203-rainbow setup`, or
clone ch32fun and point to it:

```sh
git clone https://github.com/cnlohr/ch32fun.git ../ch32fun
cd ch32v203-pwm-simple
make CH32FUN=../ch32fun/ch32fun
```

Build:

```sh
cd ch32v203-pwm-simple
make
```

Outputs:

- `firmware.bin` - raw binary, flash at `0x08000000`
- `firmware.hex` - Intel HEX, 0-based

## Flash

1. Set **BOOT0=1, BOOT1=0** and reset/power-cycle.
2. Plug in USB-C. The chip appears as `4348:55e0`.
3. Flash `firmware.bin` at **`0x08000000`**, or load `firmware.hex`.

With WCHISPTool:

- CH32V20x / CH32V203 / USB
- load `firmware.bin`, start address `0x08000000`
- Download

With wchisp:

```bat
wchisp.exe flash firmware.bin
```

4. Set **BOOT0=0**, power-cycle.

## Wire the test LED

```
PA3 ---- 330R ---- LED anode
LED cathode ---- GND
```

It should blink at 1 Hz. A scope on PA3 should show 1 kHz PWM at 50% for
500 ms, then 0 V for 500 ms.

If the normal LED blinks, PA3/TIM2 and the board are fine. The WS2812 issue
is then the LED side (5 V power, ground, DIN, 3.3 V data level) or the
WS2812 protocol.

## No USB updates

This version has no USB CDC and no resident bootloader. To update it, flash
again with BOOT0=1. The advanced version with USB-C reflashing is in
`../ch32v203-rainbow/`.

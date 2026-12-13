# Core: the hardware layer under JT-4000 Micro Expanded

The C layer between the JT-4000 Micro's hardware and the firmware in `../firmware`: display,
lights, buttons, knobs, touch keyboard, 32 kHz audio, the analog filter, USB MIDI, storage that
survives power-off, and a set of sound building blocks. It began as the open-source JT-4000 SDK by
Helge Sverre (MIT; see the main README for credits). The firmware is the only product built on it,
plus two small programs in `examples/`: `hello` (a smoke test) and `bringup` (hardware stages).

Everything here has run on a real JT-4000 Micro at the full 170 MHz clock.

The same image also supports the JT-4000M (the version with a MIDI socket): it finds out at
start-up which synth it is on, uses the JT-4000M's display pin and reads its MIDI socket.
That support is built from the JT-4000M's stock firmware and runs in the simulator
(`--board m`). It has not been tried on a JT-4000M; see "JT-4000M differences" in
`../docs/HARDWARE.md`.

## Requirements

- `arm-none-eabi-gcc` and `arm-none-eabi-binutils` (Homebrew formulas of the same names)
- `uv` (runs the packaging, flashing and simulator tools in `../tools`)

## Use

These are the `make` targets, run from the repository root. The `justfile` wraps them
(`just flash`); see the main README.

```
make                    # build the firmware -> build/expanded/expanded.cry.bin
make flash              # build and flash (about 3 seconds)
make sim                # run in the simulator and draw the display
make APP=hello flash    # one of the small programs in core/examples
uv run --with unicorn tools/emu.py build/expanded/expanded.bin --key --wav out.wav   # capture the DAC
```

Flashing needs the synth in update mode. `make flash` restarts the synth into update mode
when it runs stock firmware, or firmware that calls `jt_usb_init()`. Otherwise hold
**OSC + SETTINGS** while switching the synth on.

To return to stock firmware: `uv run tools/flash.py flash stock/JT-4000_INTFLASH_CRY_V115.bin`.

## API (`include/jt4000.h`)

| Function | Does |
|---|---|
| `jt_init()` | 170 MHz clock, GPIO, display, lights, knobs, keyboard |
| `jt_delay_ms(ms)` | blocking delay (SysTick, polled) |
| `jt_board()` | `JT_BOARD_MICRO` or `JT_BOARD_M`, found by `jt_init`; `DEFS=-DJT_BOARD_FORCE=JT_BOARD_M` skips the test |
| `jt_oled_clear/pixel/text/flush` | 128×32 frame buffer; 8×8 font gives 16×4 characters |
| `jt_oled_line`, `jt_oled_text_big`, `jt_oled_get`, `jt_oled_invert` | lines, scaled text, pixel read-back, whole-panel invert |
| `jt_button_osc()`, `jt_button_settings()` | the two buttons wired to the MCU |
| `jt_leds(mask)` | the six button lights (`JT_LED_*`) |
| `jt_keys_raw(buf)` | scanned buttons: LFO, FILTER, AMP, ARP, SELECT press (`JT_KEY_*`) |
| `jt_pot(n)` | `JT_ADC_CUTOFF`, `JT_ADC_RESONANCE`, `JT_ADC_KEYBOARD` (key-down line; always 4095 on a JT-4000M), 0..4095 |
| `jt_keyboard()` | 16 key bits; `jt_keyboard_lowest()` gives the lowest held key |
| `jt_encoder()` | SELECT knob position |
| `jt_i2c_write/read` | the bus with the EEPROM and LED/key chip |
| `jt_store_read/write(at, data, n)` | 24 KiB that survives power-off: the part of the EEPROM the stock firmware never uses, so its presets stay intact. Main loop only; 0.4 ms a byte to read, about 50 ms per 64 changed bytes to write |
| `jt_store_save/load(at, tag, data, n)` | the same with a name and a checksum in front (n + 8 bytes); `load` leaves `data` alone unless an intact record with that tag is there, so defaults stay |
| `jt_audio_init(render)` | 12-bit DAC at 32 kHz; `render(out, n)` is called from an interrupt for each 2 ms block |
| `jt_filter(cutoff, resonance)` | the analog filter, each 0..1000 |
| `jt_usb_init()` | class-compliant USB-MIDI device "JT-4000 Expanded" (`1397:127D`), runs from the USB interrupt. Also answers the flasher's "reboot to update mode" message from that interrupt, so `make flash` works whatever the main loop is doing |
| `jt_midi_get(ev)` | next received MIDI event (4 bytes), false when none. `ev[0] & 0x0F` is the kind; `ev[0] & 0xF0` is 0 for USB and `JT_MIDI_SOCKET` for the JT-4000M's MIDI socket |
| `jt_midi_socket_init()` | the JT-4000M's MIDI socket (input, 31250 baud). `jt_init` calls it; it does nothing on a JT-4000 Micro. Works without `jt_usb_init` |
| `jt_midi_send(status, d1, d2)`, `jt_midi_send_sysex(msg, n)` | send to the host |
| `jt_poll_escape()` | optional: call in the main loop to make OSC + SETTINGS, held while the firmware runs, restart into update mode |
| `jt_enter_update_mode()` | set the bootloader's EEPROM flag and reset |
| `jt_reset()` | system reset |
| `jt_irq_off()`, `jt_irq_on()` | hold the audio interrupt off around a change it must see whole (starting a note) |

## Sound blocks (`include/jt_dsp.h`)

Each block is one struct and one `next` function, works in float and uses no C library.

| Block | Purpose |
|---|---|
| `jt_osc_t` | saw, square (both band-limited), triangle, sine, noise |
| `jt_env_t` | attack, decay, sustain, release |
| `jt_lfo_t` | sine, triangle, square, random steps |
| `jt_svf_t` | digital low/band/high-pass filter, stable while swept |
| `jt_tape_t` | a loop of recent audio in your own buffer: delays, and the source for grains |
| `jt_grains_t` | four overlapping slices of the tape replayed at another pitch |
| `jt_reverb_t` | four cross-fed delay lines, 5 KiB, tuned for a 16 kHz call rate |
| `jt_gate_t` | a gate for gated reverb: opens on a trigger or a loud key signal, holds, closes (from upstream) |
| `jt_exp2`, `jt_note_hz`, `jt_sin`, `jt_rand`, `jt_softclip`, `jt_sqrt` | maths helpers |

The DAC feeds the analog filter, so digital effects sit before it: closing the cutoff knob also closes the reverb tail.

## On the computer

`make host` builds the firmware as a shared library for this computer, with `host/host.c`
standing in for the hardware; `just host` shows it in a window that looks like the synth
and plays it (`tools/panel.py`). `make wasm` builds the same source for the browser, for the
editor's simulator. See the main README.

## Examples

| Example | Shows |
|---|---|
| `hello` | the smallest firmware: display, inputs |
| `bringup` | the start-up stages, for finding out what the hardware needs |

## Rules the bootloader imposes

The build handles these; they matter if you change the linker script or packer.

- Linked at `0x08008000`, at most 98,288 bytes.
- `vector[0]` (initial SP) at most `0x20007FF8`: the bootloader pops 8 bytes from it.
- The trailer declares a length of at least `0x10000`; the checksum covers that range.
- Never write flash below `0x08008000`: the bootloader is not write-protected.

## Known pitfalls

- Give every hardware wait a time limit. An unbounded wait on the ADC left the synth dark and unresponsive.
- Look register bits up in RM0440 or the stock firmware, not from memory. The USB clock enable is `RCC_APB1ENR1` bit 23 on this chip; bit 26 (from another STM32 family) gave a device that never appeared on the bus.
- Poll the touch keyboard about every 10 ms and debounce it; read without a pause, it returns gaps.
- Do not draw to the display or use I2C from the audio callback.
- The simulator checks logic, not hardware timing: the ADC and stack-pointer faults only showed on the synth.

Details: `../docs/BOOTLOADER.md`, `../docs/HARDWARE.md`.

## Credits

`third_party/font8x8_basic.h`: public-domain 8×8 font by Daniel Hepper.

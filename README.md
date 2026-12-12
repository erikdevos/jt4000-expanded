# JT-4000 Expanded

Custom firmware for the Behringer JT-4000 Micro, and a browser editor to play with it from your
computer over USB. The firmware turns the synth into an eight-voice performance instrument:
112 presets in seven banks (16 slots of your own), eleven waveforms including a supersaw, a real
ADSR envelope, a voice limit down to mono, an arpeggiator with latch, a 16-step sequencer that
follows a MIDI clock, and a menu of effects. The editor, **JT-4000 Expanded Editor**, shows every
setting at a glance, edits patches and step sequences, controls the synth live, and has a
simulator that makes the sound in your browser when no synth is connected.

This project is unofficial and is not affiliated with or endorsed by Behringer / Music Tribe.
You flash your synth at your own risk; see [Safety and recovery](#safety-and-recovery) for why the risk is
small.

![The JT-4000 Micro running the firmware, with its 128 x 32 pixel display shown large](docs/expanded.png)

## Quick start

Requires `arm-none-eabi-gcc`, `make`, [`uv`](https://docs.astral.sh/uv/) and
[`just`](https://github.com/casey/just). Developed and tested on macOS. Not tested on Linux or
Windows; the only macOS-specific part is `fwfetch.py`'s default path to SynthTribe. The editor
needs Chrome or Edge for the synth (Web MIDI); the simulator in it works in any recent browser,
and `emcc` ([Emscripten](https://emscripten.org/)) builds it.

```sh
brew install arm-none-eabi-gcc arm-none-eabi-binutils uv just     # macOS
```

All commands run from the repository root. `just` on its own lists them.

```sh
just fetch            # download the stock firmware once, so you can go back
just flash            # build the firmware and flash it to the synth
just editor           # the browser editor, with the simulator
just host             # or run the firmware in a window on this computer, with sound
just stock            # flash the stock firmware again
just stock-m          # the same on a JT-4000M (not yet tried on one)
```

Connect the synth by USB and switch it on before `just flash`. The flasher restarts the synth
into update mode by itself, from stock firmware and from this firmware. If it reports "synth not
found", hold **OSC + SETTINGS** while switching the synth on (the button lights blink) and run
the command again.

The stock firmware is Behringer's and is not part of this repository. `just fetch` downloads it
from Music Tribe's update server the way SynthTribe does, into `stock/`.

The firmware has its own README with every control, every preset, the menu and the protocol the
editor speaks: [`firmware/README.md`](firmware/README.md).

### All commands

| Command | Does |
|---|---|
| `just build` | Build the firmware without flashing |
| `just flash` | Build and flash |
| `just editor [port]` | The editor: a patch editor with a preset pop-up and map, a step editor, remote control over USB and a simulator of the synth (needs `emcc` for the simulator) |
| `just site` | The editor as a static site in `build/site` for a web host (needs `emcc`) |
| `just host` | Run the firmware in a window that looks like the synth, with sound |
| `just shot [app] [ms]` | Save a picture of the window after `ms` milliseconds |
| `just video [app] [ms] [file]` | Save a video with sound |
| `just sim` | Run the ARM binary in the simulator and print the display |
| `just fetch`, `just stock`, `just stock-m` | Download, and flash, the stock firmware of a JT-4000 Micro or a JT-4000M |
| `just check-remote` | Check the editor protocol, the arpeggiator and the MIDI clock in the host build |
| `just check-wasm` | Check that the editor's browser simulator sounds like the host build (needs `emcc` and `node`) |
| `just check` | Lint the tools and build everything |

Without `just`, the same builds are `make` targets; see [`core/README.md`](core/README.md).

## Try it without the synth

`just host` compiles the firmware's source for your computer and runs it in a window drawn after
the instrument, with sound. Click and drag the controls, press P for a screenshot and R to
record a video. The window runs the real code on simulated hardware: the analog filter is a
digital approximation and there is no USB. `just sim` runs the actual ARM binary, slowly and
without a window; use it to prove that a build runs. Judge sound on the synth.

`just editor` has a second simulator, the same firmware built for WebAssembly, which runs in
the browser page and takes the editor's controls as if it were the synth.

## On a phone or tablet

The editor is laid out for touch screens and installs as a web app (`just site` builds it for a web
host). Safari has no Web MIDI, so on an iPhone the way to the synth is a small app of our own in `ios/`
(the editor in a web view, with Web MIDI on CoreMIDI), which you sign yourself and do not publish. It is
written and its pieces are tested on a Mac with the real synth, not yet on an iPhone. Building it,
putting it on a phone and what has not been tested: [`docs/MOBILE.md`](docs/MOBILE.md).

## What you are working with

| | |
|---|---|
| Processor | STM32G431KBT6: Cortex-M4 with FPU, 170 MHz |
| Memory | 96 KiB of flash for the firmware, 32 KiB of RAM |
| Audio | 12-bit DAC, 32 kHz, mono, followed by the analog filter |
| Display | 128 × 32 OLED (16 × 4 characters) |
| Controls | 16 touch keys, 6 lit buttons, a push encoder, cutoff and resonance knobs |
| Connection | USB (MIDI when running, serial in update mode) |

The analog filter comes after the DAC, so it filters everything, digital effects included.

The JT-4000M (the version with a MIDI socket) has the same processor and firmware format. The
image detects it at start-up, moves the display's data/command line to the JT-4000M's pin and
delivers the socket's MIDI through `jt_midi_get`. This is built from the JT-4000M's stock
firmware and runs in the simulator (`tools/emu.py --board m`); it has not been tried on a
JT-4000M. Read [`docs/JT-4000M.md`](docs/JT-4000M.md) before the first flash on one.
`tools/flash.py` refuses to put one synth's stock firmware on the other.

## Safety and recovery

The factory bootloader lives in the first 32 KiB of flash and is never touched by flashing.
It checks the firmware image before starting it and offers three ways into update mode:

1. Hold **OSC + SETTINGS** while switching on. This works whatever firmware is flashed.
2. If an image fails its check (after an interrupted flash), the synth starts in update mode.
3. Running firmware asks for it (the stock firmware over SysEx, this firmware the same way).

A broken firmware is recovered by holding **OSC + SETTINGS** at power-on. The only code that
can do permanent damage is code that writes to flash below `0x08008000`; this repository
contains none.

Your presets are stored in a separate memory chip (an EEPROM). The firmware's storage
functions use only a part of it that the stock firmware never touches, so the stock presets
survive. Firmware that writes the chip directly might overwrite them. Back up first, on stock
firmware, with `uv run tools/sysex.py dump presets -o dumps/all-presets.syx`. On a JT-4000M
use `just fetch --m` for the stock firmware; see [`docs/JT-4000M.md`](docs/JT-4000M.md).

## Repository map

| Path | Content |
|---|---|
| `firmware/` | The firmware: `main.c`, the wave tables, and its README |
| `core/` | The hardware layer under it: drivers, DSP blocks, the linker script, the host build, and two small programs (`hello`, `bringup`) |
| `editor/` | The browser editor: `index.html`, the simulator's AudioWorklet; `data.js` and `expanded.wasm` are generated by `just editor` |
| `ios/` | The iPhone app: the editor in a web view with Web MIDI on CoreMIDI (`App/`, `Shared/`), its parser test, and a Mac test program (`MacHarness/`) |
| `tools/` | Flashing and packaging (`flash.py`, `fwpack.py`, `fwfetch.py`, `fwcrypt.py`), the simulators (`emu.py`, `panel.py`), the editor's generator and checks, and `sysex.py` for the stock firmware |
| `docs/` | `HARDWARE.md` (pins, parts), `BOOTLOADER.md` (start-up rules, update protocol), `SYSEX.md`, `JT-4000M.md`, `MOBILE.md` (the editor on a phone) |
| `docs/research/` | How the stock firmware works: image format and encryption, memory map, earlier work, Ghidra scripts, captures |
| `stock/` | Empty until you run `tools/fwfetch.py` (`--all --decrypt` for every version, decrypted, as the Ghidra scripts expect) |
| `AGENTS.md` | Working rules for AI coding agents |

The tools end with a one-line `error:` on failure; set `JT_DEBUG=1` for the traceback.

## Building with an AI agent

`AGENTS.md` tells a coding agent how to work in this repository: the build, simulate and
flash loop, the limits of the chip, and the bugs behind each rule.

## Licence

MIT, see `LICENSE`. That covers this repository's code and documentation, not Behringer's
firmware.

## Credits

This project grew from the open-source JT-4000 SDK by Helge Sverre
([HelgeSverre/jt4000-sdk](https://github.com/HelgeSverre/jt4000-sdk), MIT). The hardware layer in
`core/`, the flasher and packer, the simulators and the reverse-engineering notes in `docs/` are
his work, with our changes on top; the firmware and the editor are ours. We keep an `upstream`
remote to his repository and have taken over a few later improvements from it: the gate block in
`core/include/jt_dsp.h`, the EEPROM that survives the window's power switch, a bootloader finding
in `docs/BOOTLOADER.md`, the MIDI-clock approach and the accent colours of the editor. The commits
and the comments in the code name where each came from.

- 8×8 font: Daniel Hepper, public domain (`core/third_party/font8x8_basic.h`).
- Earlier work on the JT-4000 and related Behringer devices: see
  [`docs/research/PRIOR-WORK.md`](docs/research/PRIOR-WORK.md).

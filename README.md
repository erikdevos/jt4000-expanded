# JT-4000 Micro Expanded

![The JT-4000 Micro running JT-4000 Micro Expanded, with its 128 x 32 pixel display shown large](docs/expanded.png)

**JT-4000 Micro Expanded** is custom firmware for the Behringer JT-4000 Micro that turns the synth
into an eight-voice performance instrument. The **JT-4000 Expanded Editor** is a browser editor that
goes with it: it shows every setting at a glance, edits patches and step sequences, controls the
synth live over USB, and has a simulator that plays the real firmware in your browser when no synth
is connected.

**Try the editor now:** <https://erikdevos.github.io/jt4000-expanded/>
(Chrome or Edge to connect a synth over USB; the simulator works in any recent browser.)

This project is unofficial and is not affiliated with or endorsed by Behringer / Music Tribe.
You flash your synth at your own risk; see [Safety and recovery](#safety-and-recovery) for why the
risk is small.

## The firmware

- **Eight voices**, each with two oscillators and a triangle sub, through a velocity-aware resonant
  filter, a set of effects and a dark, damped reverb. The output is mono.
- **112 presets** in seven themed banks: pads, strings and brass; keys, bass and leads; retro 80s;
  dance (supersaw and acid); dream; cinematic and effects; and 16 slots of your own. Tweaks can be
  saved per preset and survive power-off.
- **Eleven waveforms**, including a supersaw, and a real **ADSR** envelope.
- **A voice limit** from eight voices down to mono, with glide.
- **An arpeggiator** with latch that also plays notes from USB, and a **16-step sequencer** that
  survives power-off and **follows a MIDI clock**.
- **A menu of effects and sound options**: drive, amp-style distortion, destroy, crush, echo, tape wobble, chorus,
  flanger, phaser, tremolo, shimmer, limiter, noise, drift, gate and ring modulation, plus scales
  and chords on the touch keys.
- Every button has a **tap and a hold-and-turn layer**, so most things are reachable without the menu.

Every control, every preset, the menu and the protocol the editor speaks:
[`firmware/README.md`](firmware/README.md).

## The editor

- **Patch editor** with a preset pop-up and map, and a custom envelope editor.
- **Step editor** for the sequencer.
- **Remote control** of a connected synth over USB MIDI (Web MIDI: Chrome or Edge), with a load
  meter for the synth's processor.
- **Simulator**: the firmware itself, built for WebAssembly, runs in the page and takes the editor's
  controls as if it were the synth. Play it with your computer keyboard.
- Patches, libraries and patterns can be exported and imported as files.
- Laid out for phones and tablets, and installable as a web app. See [On a phone or tablet](#on-a-phone-or-tablet).

## Playing the synth

Most functions have no label on the panel, so here is what the buttons do. **Tap** is a short press.
**Hold and turn** means: keep the button down and turn SELECT, the push encoder. While you turn, the
display shows the value.

| Control | Tap | Hold and turn SELECT |
|---|---|---|
| 16 touch keys | Play notes (or the notes of a scale, or chords: see the menu) | |
| Cutoff and resonance | The analog filter and the voice filters | |
| SELECT turn | Previous or next preset (1 to 112) | |
| OSC | Next waveform | Detune: how wide the oscillators spread |
| LFO | Motion on or off (vibrato and a slow filter breath) | How much motion |
| FILTER | Filter envelope on or off | How far the filter opens |
| AMP | Next envelope shape | Envelope time: attack and release |
| ARP | Arpeggiator on or off | Reverb amount and length |
| SETTINGS | Switch between the PLAY and SEQ pages | Octave, -2 to +2 |

### Hidden functions

- **Pick a preset quickly:** hold SETTINGS and touch one of the 16 keys. Key 1 to 16 is preset 1 to 16
  *of the bank you are in* (banks are 1 to 16, 17 to 32, and so on). SELECT steps through all presets in
  order, so turning it past the end of a bank takes you to the next one.
- **Save your tweaks:** change a sound with the buttons or the menu (a `*` appears after the preset
  number), then hold SELECT for 1 to 3 seconds. It is saved for that preset and survives power-off.
  Release sooner (under 1 s) to drop your tweaks and go back to the saved sound. Hold for over 3 seconds
  to forget the saved tweaks and go back to the factory sound. The display shows what releasing will do.
- **Your own sounds:** presets 97 to 112 are USER slots, a plain pad to build on. Shape one, then
  save it the same way.
- **Arpeggiator:** tap ARP. Hold a key and it repeats at once; hold several and they play as one
  arpeggio. Tap ARP again to switch it off. The mode (UP, DOWN, UP DOWN, RANDOM), the rate and the
  octaves are in the menu, items 27 to 29. It also plays notes that arrive over USB MIDI.
- **Latch:** hold ARP for about half a second without turning. Notes keep sounding after you let go; the
  next touch releases them and plays the new ones. With the arpeggiator on, latch keeps the arpeggio running.
  Hold ARP again to switch latch off.
- **Menu (effects and settings):** hold SETTINGS for about 0.6 seconds, without touching anything else.
  The SETTINGS light stays on and the display shows an item with its value, for example `08/29`.
  Turn SELECT to change the value, press SELECT for the next item, hold SELECT for half a second for the
  previous one. Tap SETTINGS to close. The keys keep playing while the menu is open.
  - **Items 1 to 23 are the sound and effects of the current preset:** drive, dist (an amplifier-style
    distortion, with its own speaker darkness), destroy, crush, delay (with
    time, feedback and darkness), tape wobble, chorus, flanger, phaser, tremolo, shimmer, limiter, noise,
    pwm, sync, drift, glide, gate and ring modulation. Everything is off at 0. They are saved with the
    preset's tweaks.
  - **Items 24 to 29 are for playing** and are saved separately: scale, root note, chord, arpeggiator
    mode, arpeggiator rate and arpeggiator octaves.
- **Tempo:** tap SETTINGS to go to the SEQ page, then hold ARP and turn SELECT (60 to 180 BPM). The
  arpeggiator, the tremolo, the gate and the sequencer all follow this tempo. If a MIDI clock arrives
  over USB (from a DAW or a drum machine), the synth follows that instead and the SEQ page shows
  `EXT RUN` or `EXT STOP`.
- **Step sequencer (SEQ page):** touch a key to select one of 16 steps, turn SELECT for its pitch, press
  SELECT to switch the step on or off, and tap ARP to run or stop. The sequence plays with the current
  preset and is kept over power-off.
- **Scales and chords:** pick a scale in the menu (item 24) and all 16 keys play notes of that scale, so
  nothing sounds wrong. Pick a chord (item 26) and every key plays a chord.

### What the display shows

The play page shows the preset number, its family (for example PAD or ACD), the octave, and:
`*` for a preset with tweaks, `LT` when latch is on, `SQ` when the sequencer runs, `S` when a scale is
on and `A` when the arpeggiator is on. The lights of LFO and FILTER show that the function is on, and
ARP lights while the arpeggiator or latch is on.

Every control, every preset and every menu item in full: [`firmware/README.md`](firmware/README.md).

## Quick start

### Use the editor

Open <https://erikdevos.github.io/jt4000-expanded/>. To control a synth, connect it by USB, flash
the firmware (below), and pick the synth's port in the editor's header. Without a synth, the
simulator makes the sound.

### Flash the firmware

Requires `arm-none-eabi-gcc`, `make`, [`uv`](https://docs.astral.sh/uv/) and
[`just`](https://github.com/casey/just). Developed and tested on macOS. Not tested on Linux or
Windows; the only macOS-specific part is `fwfetch.py`'s default path to SynthTribe.

```sh
brew install arm-none-eabi-gcc arm-none-eabi-binutils uv just     # macOS
```

All commands run from the repository root. `just` on its own lists them.

```sh
just fetch            # download the stock firmware once, so you can go back
just flash            # build the firmware and flash it to the synth
just stock            # flash the stock firmware again
just stock-m          # the same on a JT-4000M (not yet tried on one)
```

Connect the synth by USB and switch it on before `just flash`. The flasher restarts the synth into
update mode by itself, from stock firmware and from this firmware. If it reports "synth not found",
hold **OSC + SETTINGS** while switching the synth on (the button lights blink) and run the command
again. Flashing takes about three seconds.

The stock firmware is Behringer's and is not part of this repository. `just fetch` downloads it
from Music Tribe's update server the way SynthTribe does, into `stock/`.

### Run the editor locally

```sh
brew install emscripten      # only for the simulator
just editor                  # builds the data and the simulator, and opens the editor
```

### Try the firmware without the synth

`just host` runs the firmware's source in a window drawn after the instrument, with sound. Click
and drag the controls, press P for a screenshot and R to record a video. The analog filter is a
digital approximation there and there is no USB. `just sim` runs the actual ARM binary, slowly and
without a window, to prove that a build runs. Judge sound on the synth.

### All commands

| Command | Does |
|---|---|
| `just build` | Build the firmware without flashing |
| `just flash` | Build and flash |
| `just editor [port]` | The editor on this computer (needs `emcc` for the simulator) |
| `just site` | The editor as a static site in `build/site` for a web host (needs `emcc`) |
| `just host` | Run the firmware in a window that looks like the synth, with sound |
| `just shot [app] [ms]` | Save a picture of the window after `ms` milliseconds |
| `just video [app] [ms] [file]` | Save a video with sound |
| `just sim` | Run the ARM binary in the simulator and print the display |
| `just fetch`, `just stock`, `just stock-m` | Download, and flash, the stock firmware of a JT-4000 Micro or a JT-4000M |
| `just check-remote` | Check the editor protocol, the arpeggiator and the MIDI clock in the host build |
| `just check-wasm` | Check that the editor's simulator sounds like the host build (needs `emcc` and `node`) |
| `just check` | Lint the tools and build everything |

Without `just`, the same builds are `make` targets; see [`core/README.md`](core/README.md).

## On a phone or tablet

The editor is laid out for touch screens and installs as a web app. Safari has no Web MIDI, so on
an iPhone the way to the synth is a small app in `ios/` (the editor in a web view, with Web MIDI on
CoreMIDI), which you sign yourself and do not publish. It is written and its pieces are tested on a
Mac with the real synth, not yet on an iPhone. Building it and what has not been tested:
[`docs/MOBILE.md`](docs/MOBILE.md).

## The hardware

| | |
|---|---|
| Processor | STM32G431KBT6: Cortex-M4 with FPU, 170 MHz |
| Memory | 96 KiB of flash for the firmware, 32 KiB of RAM |
| Audio | 12-bit DAC, 32 kHz, mono, followed by the analog filter |
| Display | 128 × 32 OLED (16 × 4 characters) |
| Controls | 16 touch keys, 6 lit buttons, a push encoder, cutoff and resonance knobs |
| Connection | USB (MIDI when running, serial in update mode) |

The analog filter comes after the DAC, so it filters everything, digital effects included.

The JT-4000M (the version with a MIDI socket) has the same processor and firmware format. The image
detects it at start-up and delivers the socket's MIDI too. This is built from the JT-4000M's stock
firmware and runs in the simulator; it has **not been tried on a JT-4000M**. Read
[`docs/JT-4000M.md`](docs/JT-4000M.md) before the first flash on one.

## Safety and recovery

The factory bootloader lives in the first 32 KiB of flash and is never touched by flashing. It
checks the firmware image before starting it and offers three ways into update mode:

1. Hold **OSC + SETTINGS** while switching on. This works whatever firmware is flashed.
2. If an image fails its check (after an interrupted flash), the synth starts in update mode.
3. Running firmware asks for it (the stock firmware over SysEx, this firmware the same way).

A broken firmware is recovered by holding **OSC + SETTINGS** at power-on. The only code that can do
permanent damage is code that writes to flash below `0x08008000`; this repository contains none.

Your presets are stored in a separate memory chip (an EEPROM). The firmware only uses a part of it
that the stock firmware never touches, so the stock presets survive. Back up first, on stock
firmware, with `uv run tools/sysex.py dump presets -o dumps/all-presets.syx`. On a JT-4000M use
`just fetch --m` for the stock firmware; see [`docs/JT-4000M.md`](docs/JT-4000M.md).

## Repository map

| Path | Content |
|---|---|
| `firmware/` | The firmware: `main.c`, the wave tables, and its README |
| `editor/` | The browser editor: `index.html` and the simulator's AudioWorklet; `data.js` and `expanded.wasm` are generated by `just editor` |
| `core/` | The hardware layer under the firmware: drivers, DSP blocks, the linker script, the host build |
| `ios/` | The iPhone app: the editor in a web view with Web MIDI on CoreMIDI |
| `tools/` | Flashing and packaging, the simulators, the editor's generator and checks |
| `docs/` | Hardware, bootloader, SysEx, JT-4000M and phone notes; `docs/research/` on how the stock firmware works |
| `AGENTS.md` | Working rules for AI coding agents |

The editor is published to GitHub Pages from `main` by
[`.github/workflows/pages.yml`](.github/workflows/pages.yml).

## Licence and credits

MIT, see `LICENSE`. That covers this repository's code and documentation, not Behringer's firmware.

This project grew from the open-source JT-4000 SDK by Helge Sverre
([HelgeSverre/jt4000-sdk](https://github.com/HelgeSverre/jt4000-sdk), MIT). The hardware layer in
`core/`, the flasher and packer, the simulators and the reverse-engineering notes in `docs/` are
his work, with our changes on top; the firmware and the editor are ours. A few later improvements
were taken over from his repository; the commits and the comments in the code name where each came
from.

- 8×8 font: Daniel Hepper, public domain (`core/third_party/font8x8_basic.h`).
- Earlier work on the JT-4000 and related Behringer devices:
  [`docs/research/PRIOR-WORK.md`](docs/research/PRIOR-WORK.md).

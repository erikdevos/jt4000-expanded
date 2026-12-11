# cinema: a polyphonic performance synth with 80 filmic presets and 16 slots of your own

`cinema` is played like a piano. Eight voices, each two oscillators and a triangle sub,
pass through a velocity-aware resonant low-pass filter, a set of effects and a dark, damped reverb.
SELECT steps through 96 presets: 80 factory sounds in five banks and 16 USER slots in a sixth. Every button has two layers: a tap switches something, and holding the
button while turning SELECT sets how much. The output is mono.

```sh
just host cinema      # in the desktop window, with sound
just flash cinema     # on the synth
```

## Controls

| Control | Tap | Hold and turn SELECT |
|---|---|---|
| SELECT turn | Previous or next preset, 1 to 96, wrapping | |
| SELECT press | Tweaks back to the preset | See below |
| OSC | Saw, square or triangle | Detune: how wide the ensemble is |
| LFO | Motion on or off (vibrato and a slow filter breath) | Motion amount |
| FILTER | Filter envelope on or off | How far the filter opens |
| AMP | Envelope PAD, LEAD, PLUCK, SWELL, HIT, ORGAN, STAB or BOW | Envelope time: attack and release, 0.25 to 4 times |
| ARP | Latch on or off | Reverb amount and length |
| SETTINGS | PLAY or SEQ page | Octave, -2 to +2 |
| SETTINGS + touch key | Preset 1 to 16 of the current bank (1 to 16, 17 to 32, 33 to 48, 49 to 64, 65 to 80, 81 to 96) | |
| SETTINGS held 0.6 s, nothing else touched | Opens the menu (see below) | |
| Touch keys | Play 16 notes from B2, or the notes of a scale (SCALE in the menu), or chords (CHORD) | |
| Cutoff and resonance | The analog filter and the voice filters | |

The display shows the preset number, its family, the octave and `LT` (latch) or `SQ`
(sequencer running). A `*` after the number marks a preset with tweaks. While you turn, it shows
the value. The lights of LFO and FILTER show that the function is on, ARP lights while latch is
on, and a button lights while it is held.

Holding SELECT shows what letting go does:

| Held | Does |
|---|---|
| Under 1 s | Back to the preset, as saved or else as it came |
| 1 to 3 s | Save the tweaks for this preset; they survive power-off |
| Over 3 s | Forget the saved tweaks, back to the factory sound |

**Latch** keeps notes sounding after you let go of the keys. The next touch, after all keys
were up, releases them and plays the new notes.

## What the presets copy

The Pro 800 is a copy of the Sequential Prophet-600. The traits that carry over, and where
each lives in the code:

- **Two oscillators a voice.** Oscillator A and B are detuned against each other (the OSC hold),
  and B can sit a fifth or an octave above A (`interval`). A fifth or an octave on top is what
  opens a pad.
- **A fat sound before any filtering.** Both oscillators are saws in most presets, with a sub.
- **A resonant low-pass filter with its own envelope.** The filter envelope either follows the
  amplitude (pads, brass swells) or decays by itself (`fdec`): that is the percussive bass,
  pizzicato and stab.
- **Poly-mod.** The filter envelope also bends the pitch of oscillator A (`pmod`): zaps that fall,
  brass that scoops up to the note, the beating of a bell.
- **Percussive, snappy envelopes next to slow pads.** Eight envelope shapes.

The Prophet-600 had no pulse-width modulation, oscillator sync, noise source or effects. The cinema
firmware adds them, per preset, in the menu (see below): they are what makes the string machines,
sync leads, breathy flutes and the chorus pads possible.

## Presets

Bank 1 (SETTINGS + key 1 to 16) is orchestral, bank 2 is keys, bass, leads and effects, bank 3 is dream: warm, slow, with a long echo, bank 4 is cinematic (hits, drops, tension, frozen pads, choirs) and bank 5 is retro 80s (string machines, pulse leads, keys, flutes, bass). Bank 6 holds 16 empty USER slots.

| # | Name | Family | Character |
|---|---|---|---|
| 1 | WARM PAD | PAD | The neutral one: squares, a sub, slow bloom, calm motion |
| 2 | DAWN | PAD | Saws, bright and nearly steady, opens slowly |
| 3 | DUSK | PAD | Dark squares on a heavy sub, still, a hint of poly-mod |
| 4 | TAPE PAD | PAD | Lo-fi: dark squares, a lot of motion, a slow poly-mod drift |
| 5 | FIFTHS | PAD | Oscillator B a fifth up, no sub: open and hollow |
| 6 | NEBULA | PAD | Triangles, swell, slow breathing, no sub, reverb kept clear |
| 7 | STRINGS | STR | Wide detuned saws, soft vibrato |
| 8 | MELLOFLT | STR | Mellotron-style flute: triangles, bowed, no sub, big reverb |
| 9 | CELLOS | STR | Low, heavy sub, very steady |
| 10 | VIOLINS | STR | Bright, no sub, lots of vibrato |
| 11 | PIZZ | STR | Plucked squares, the filter decays by itself |
| 12 | BRASS | BRS | Fast attack, the filter opens wide with the note |
| 13 | FANFARE | BRS | A blast that settles, with a pitch scoop |
| 14 | SWELLBRS | BRS | A slow brass swell |
| 15 | STABS | BRS | Short chords with a falling filter |
| 16 | HORNS | BRS | Squares with a fifth on top: round and hollow |
| 17 | GLASS | KEY | Bright triangles that decay, a faint pitch drift |
| 18 | BELL | KEY | A fifth apart, a pitch that settles: it beats like a bell, with a little ring modulation |
| 19 | JUNOKEYS | KEY | 80s chord keys: squares, a long soft pluck, light poly-mod |
| 20 | MARIMBA | KEY | An octave up, very short |
| 21 | SUB BASS | BAS | Deep and steady |
| 22 | PLK BASS | BAS | The percussive Prophet bass |
| 23 | OCTBASS | BAS | Bass with an octave on top |
| 24 | REESE | BAS | Two wide saws and slow motion |
| 25 | SAWLEAD | LED | A saw lead with vibrato |
| 26 | SQRLEAD | LED | A square lead |
| 27 | SOLO 5TH | LED | Lead with a fifth on top |
| 28 | DRONE | FX | Dark, deep sub, long release, reverb held back |
| 29 | RISER | FX | A held key opens slowly over several seconds |
| 30 | IMPACT | FX | A low square with a hard start and a long tail |
| 31 | ZAP | FX | A pitch that falls fast: poly-mod |
| 32 | SHIMMER | FX | Triangles an octave apart, slow swell, large reverb |
| 33 | VELVET | DRM | The big warm pad: soft squares, a little sub, calm motion |
| 34 | TAPE SEA | DRM | Lo-fi: dark squares, much motion, slow poly-mod drift, a hint of drive |
| 35 | AMBER | DRM | Round triangles, slow bloom |
| 36 | MOONLIT | DRM | Airy triangles with a fifth on top, a long echo |
| 37 | HAZE | DRM | Very wide squares, nearly still |
| 38 | CHOIR 80 | DRM | A breathy ensemble: triangles, bowed attack, gentle drift |
| 39 | MEMORY | DRM | A Juno-style chord pad with a rhythmic echo |
| 40 | FADEOUT | DRM | The filter closes slowly, the echo repeats long |
| 41 | MIRAGE | DRM | Triangles an octave apart, strong motion |
| 42 | LULLABY | DRM | A music box: triangles a fifth apart, a long echo |
| 43 | DREAMKEY | DRM | Soft 80s pluck keys on a big echo |
| 44 | SLOWDIVE | DRM | A huge triangle wash with a hint of drive |
| 45 | SUNSET | DRM | A soft, round horn pad, a fifth on top |
| 46 | NEON | DRM | A soft triangle lead with a long echo |
| 47 | DRIFT | DRM | A slowly moving pad with an unstable pitch |
| 48 | AFTERGLO | DRM | The big closing pad: long swell, the longest echo |
| 49 | BRAAM | CIN | A stacked-saw hit with a fifth: the blockbuster horn, a falling pitch |
| 50 | TRAILER | CIN | A big slow brass chord with drive and a wide chorus |
| 51 | DEEPHIT | CIN | A low square that drops in pitch, with fold-back distortion |
| 52 | SUBDROP | CIN | A pure sub that falls a long way |
| 53 | STING | CIN | A short stab an octave up for a cut |
| 54 | TENSION | CIN | A slow rise of wide saws with noise, a phaser and a rhythmic gate |
| 55 | WHISPER | CIN | A breathy noise-and-triangle pad |
| 56 | ICE PAD | CIN | Triangles an octave apart, shimmer, cold |
| 57 | MONOLITH | CIN | A huge dark sub drone with a hint of drive and fold |
| 58 | FROZEN | CIN | A long frozen pad: heavy shimmer, a dark echo |
| 59 | GHOSTS | CIN | Wide squares with PWM, a phaser, noise and drifting pitch |
| 60 | OBLIVION | CIN | The big one: PWM, chorus, flanger, shimmer, a long echo |
| 61 | CHOIR AH | CIN | An "ah" choir: triangles, bowed, a little breath, chorus |
| 62 | WINDS | CIN | Mostly noise, a lot of motion and a phaser |
| 63 | STRATOS | CIN | PWM squares with a chorus: a high-altitude string pad |
| 64 | NOCTURNE | CIN | Soft plucked keys, a dark echo and a slow tremolo |
| 65 | PWM STR | RET | A string machine: PWM squares and a deep chorus |
| 66 | SOLINA | RET | The 70s string-ensemble sound: chorus, a phaser, a little tape wobble |
| 67 | 80S BRS | RET | The saw brass of the 80s: fast attack, a scoop, a chorus |
| 68 | SYNTHPOP | RET | Short squares on a soft echo: pop chords |
| 69 | SYNC LD | RET | A hard-synced saw lead that sweeps with the filter envelope |
| 70 | PWM LEAD | RET | A pulse lead with a chorus and a little glide |
| 71 | CLAV | RET | A clavinet-like pluck: a short pulse, a fast filter |
| 72 | ORGAN | RET | A drawbar-style organ: sub, octave, tremolo and a phaser |
| 73 | E-PIANO | RET | A tine electric piano: triangles with an octave, tremolo and chorus |
| 74 | VIBRAPH | RET | A vibraphone: a pluck with a deep tremolo |
| 75 | FLUTE 70 | RET | A breathy 70s flute: triangles, noise, a little glide |
| 76 | WHISTLE | RET | A thin whistle lead with glide |
| 77 | SYNTHWAV | RET | A synthwave bass: a falling filter, a chorus |
| 78 | NEON BAS | RET | A PWM square bass with glide |
| 79 | ARPKEYS | RET | Plucked triangles with a fifth, made for the arpeggiator |
| 80 | GALAXY | RET | A pad-lead hybrid: PWM, chorus, phaser, shimmer and drift |
| 81 to 96 | USER 01 to 16 | USR | A plain pad to build on. Edit it, then hold SELECT 1 to 3 s to save it in that slot |

The first 32 were written from the traits above, bank 3 from a brief for warm, dreamy, soft tones (squares and triangles only, long releases, reverb 55 to 65, a little or no sub so chords stay clear, and the echo carrying the space), and banks 4 and 5 for cinematic and retro 80s sounds. None of them has been heard on the synth: judge them by ear. Change
them in `PRESET[]` at the top of `main.c`; each row lists wave, detune, sub, envelope, time,
filter envelope amount, filter decay, poly-mod, interval, motion, reverb, drive, destroy, delay, delay time and delay feedback.
The effect fields (`PRESET_FX[]`, below it) are listed by preset number: chorus, shimmer, tape wobble and so on. Presets that
are not named there have none.

Some of the older presets got effects in this version where the effect is the character: TAPE PAD, TAPE SEA, JUNOKEYS and STRINGS
(chorus), SHIMMER, NEBULA, MOONLIT and MIRAGE (shimmer), the leads (glide and PWM), DRONE and DRIFT (drift and tape wobble) and a few more.
Set an effect to 0 in the menu to hear a preset as it was.

## Menu

Hold SETTINGS for about 0.6 s without turning SELECT or touching a key: the SETTINGS light stays on and the display shows the menu item with a bar (or a word) and its place, for example `08/27`. Turn SELECT to change the value, press SELECT for the next item, hold SELECT for half a second for the previous one, tap SETTINGS (or hold it again) to close. The keys keep playing while the menu is open.

**Items 1 to 21 belong to the preset.** A change shows the `*` on the play page, and SELECT held 1 to 3 s saves it with the other tweaks. Every effect is off at 0.

| # | Item | Does |
|---|---|---|
| 1 | DRIVE | Overdrive on every voice, after its filter: a soft clip with more gain as you turn up, lopsided so it adds even harmonics |
| 2 | DESTROY | A wavefolder followed by a hard clip, on every voice after its filter. It aliases on purpose |
| 3 | CRUSH | Sample-rate and bit-depth reduction of the whole mix, from a hint of grit to a few kHz of sample rate and 5 bits |
| 4 | DELAY | Echo level |
| 5 | DLY TIME | Echo time, 60 ms to 250 ms |
| 6 | DLY FEED | Echo feedback, from one repeat to a long trail; the repeats go through a soft clip so they saturate |
| 7 | DLY DARK | A low-pass in the echo's feedback: every repeat gets duller, like tape |
| 8 | TAPE | Tape wow and flutter: a slow pitch drift on every note (up to about 7 cents) and a wobble on the echo time |
| 9 | CHORUS | A three-tap ensemble chorus. The output is mono, so it thickens and shimmers rather than widening |
| 10 | FLANGER | A short swept delay with feedback |
| 11 | PHASER | Four all-pass stages swept from 250 Hz to 2.3 kHz, with feedback |
| 12 | TREMOLO | The level wobbles at eighth notes of the tempo |
| 13 | SHIMMER | Octave-up grains of the signal go into the reverb and, a little, back into the echo line. Needs reverb: below 30 % of reverb mix it raises it to 30 % |
| 14 | LIMIT | A master limiter: the ceiling goes down and the gain up as you turn it, so chords are level and pads glued together |
| 15 | NOISE | White noise mixed into every voice before its filter: breath, wind, air |
| 16 | PWM | Pulse-width modulation of the square wave (squares only): the string-machine sound |
| 17 | SYNC | Oscillator B is hard-synced to A and swept upward by the filter envelope: the tearing sync-lead sound |
| 18 | DRIFT | Slow random pitch and cutoff wander per voice: an analog feel |
| 19 | GLIDE | Portamento, 15 ms to 1.5 s. Every new note slides from the last one |
| 20 | GATE | A rhythmic gate in sixteenths of the tempo (a fixed pattern, `x.xx.xx.x.xx.x.x`): the steps that are off drop in level, with a 3 ms glide so nothing clicks. It follows the tempo of the SEQ page |
| 21 | RING | Ring modulation by a sine a little over the last note's pitch (a ratio of 1.41, so the sidebands are not harmonic): bells, metal and sci-fi. 0 is off |

**Items 22 to 27 are for playing and are not part of a preset.** They are kept in the setup record and survive power-off.

| # | Item | Does |
|---|---|---|
| 22 | SCALE | OFF, MAJOR, MINOR, DORIAN, LYDIAN, PHRYGIAN, MAJ PENT, MIN PENT or HARM MIN. With a scale chosen each of the 16 keys is the next note of that scale from the root, so every key sounds right |
| 23 | ROOT | The root note of the scale, C to B |
| 24 | CHORD | One key plays a chord: OCTAVE, FIFTH, FIFTH+OCT, MAJOR, MINOR, SUS4, MAJOR 7, MINOR 7, ADD 9, or TRIAD and SEVENTH which stack thirds inside the chosen scale |
| 25 | ARP | OFF, UP, DOWN, UP DOWN or RANDOM: the held or latched keys arpeggiate on the sequencer's tempo |
| 26 | ARP RATE | 1/8, 1/16, 1/32 or 1/16 triplet of the tempo |
| 27 | ARP OCT | 1, 2 or 3 octaves |

The ARP button's latch combines with the arpeggiator: latch some keys and the arpeggio keeps going. The tempo comes from the SEQ page (ARP hold and turn there). A chord uses up to four voices per key, so two held chord keys leave four. In arpeggiator mode the keys play the key's lowest chord note only.

The setup record is saved when the menu closes and when you leave the SEQ page, and only if something changed. It stores the six playing settings, the tempo and the 16-step sequence, so **the sequence is now kept over power-off**. The play page shows `S` after the number when a scale is on and `A` when the arpeggiator is on.

**The 16 USER presets** start as a plain square pad. Switch to one, shape it with the buttons and the menu, then hold SELECT 1 to 3 s: it is saved in that slot and survives power-off. Holding SELECT over 3 s puts the slot back to the plain pad.

Saved tweaks from an earlier version of the firmware are ignored, because the storage format changed (`CN05`, 32 bytes per preset).

## Sequencer

SETTINGS (tap) switches to the SEQ page. It is empty and stopped at power-on.

| Control | Does |
|---|---|
| Touch keys | Select one of 16 steps |
| SELECT turn | Pitch of the step, -12 to +24 semitones from C4; a rest becomes C4 |
| SELECT press | Step on or off |
| ARP tap | Run or stop |
| ARP hold and turn | Tempo, 60 to 180 BPM |

The sequence plays with the current preset and goes out as USB MIDI notes. OSC, LFO, FILTER
and AMP keep their sound functions on this page. The sequence and tempo are kept in the setup record.

## MIDI

USB MIDI in: notes with velocity (lower velocity darkens the filter and lowers the level),
program change 0 to 95 selects a preset, CC 1 opens the filter and adds vibrato, channel and
poly aftertouch do the same. Notes played on the touch keys go out as USB MIDI. CC 20 to 100 belong
to the browser editor (see [Editor in the browser](#editor-in-the-browser)).

## Editor in the browser

`just editor` generates `tools/editor/data.js` from `main.c` (presets, effect fields, envelopes, scales), serves
`tools/editor/` on `localhost:8765` and opens it in Chrome. Web MIDI needs Chrome or Edge; Safari and Firefox do
not have it. Connect the synth by USB-C, click **Connect** and allow MIDI with SysEx.

The header holds the preset (click it for a pop-up with all 96 presets in banks, or as a heat map of every preset
against every field, with search and family filters), the load meter and the connection. Under it a strip always
shows what the sound is: waveform, envelope, filter, the effects that are on, scale, chord, arp and the sequencer.
Four tabs: **Patch** (every field as a control, the envelope, the signal path with the active effects lit),
**Play** (scale, chord, arpeggiator), **Sequencer** and **Inventory** (what the firmware contains and which
commits changed it). A playable keyboard sits at the bottom. Without a synth it works offline and nothing is sent.

The **Simulator** button runs the firmware itself in the page, so you can hear the presets and the sequencer without
the synth. It is the same source as the synth, built for WebAssembly (`make APP=cinema wasm`, with `sdk/host/host.c`
in place of the drivers) and run in an AudioWorklet by `tools/editor/sim-worklet.js`. The editor talks to it with the
same control changes and dumps as to the real synth, so every control, the step editor and the keyboard work on it.
The synth's display shows in the bottom corner, with two sliders for the cutoff and resonance knobs. Not the real
thing: the analog filter is the digital stand-in from `host.c`, so judge cutoff and resonance on the synth; there is no
CPU meter; and tweaks saved with "Save to synth" are gone after a reload. `just editor` builds it when `emcc` is
installed (`brew install emscripten`); without it the editor works as before, minus the simulator. `just check-wasm`
plays four presets through the browser build and the host build and compares the samples (they differ by 2 at most,
on a scale of 32768).

The Patch tab has a **library**: name the patch you are working on and keep it in this browser, load it back into any
preset slot (of the synth or the simulator), delete it, or export and import the whole library as a file for a
backup. It lives in the browser's local storage, so it is per browser and per address. The editor also remembers the
preset, patch and play settings you were on, so a reload brings them back, and the simulator is given them when you
switch it on. A patch loaded into the synth is only a tweak until you press **Save to synth**.

The sequencer is a step editor in the style of the TD-3 editor: a piano roll of 16 steps over three octaves (C3 to
C6). Click to place a note, click a note to delete it, drag to change its pitch; shift, transpose, reverse, invert,
copy and paste, undo, scale lock and fit, new and mutate. The pattern lives in the browser (and a library in local
storage, plus JSON export and import) until you send it: **To synth** plays it at once, **Save to synth** also
keeps it after power-off, **Live** sends every edit as you make it. The synth plays a pitch or a rest per step, so
there is no accent, slide or note length.

The page and the firmware talk through control changes on any channel, and the synth answers with one SysEx dump
whenever its state changes, from the page or from its own buttons, 80 ms after the last change.

| Message | Does |
|---|---|
| CC 20 to 53 | The 34 bytes of the patch in struct order: `CORE_FIELDS`, then `FX_FIELDS` |
| CC 54 to 59 | Scale, root, chord, arp, arp rate, arp octaves |
| CC 60 | Tempo minus 60 |
| CC 61 | Sequencer: 64 or more runs, below 64 stops |
| CC 70 to 85 | Steps 1 to 16: 0 is a rest, else the pitch plus 13 |
| CC 100 | 1 send a dump, 2 save the tweaks of this preset, 3 forget them, 4 save the playing settings and the sequence |
| Program change | Preset 0 to 95 |
| Dump `F0 7D 02` | Preset, 34 patch bytes, six playing settings, tempo minus 60, 16 steps, sequencer state, `F7` (63 bytes) |
| Load report `F0 7D 03` | Load, voices, shed, `F7` (7 bytes), four times a second whether or not anything changed. Load is the longest block of the last 250 ms in % of the time a block has, 0 to 127; over 100 means a block ran late. Voices is 0 to 8. Shed is 1 while the synth cuts releases short because the load is high. |

Values above a field's range are clamped. The field order and the 34 bytes are checked at build time
(`_Static_assert` in `main.c`) and by `tools/cinema_data.py`, so a new field must be added to the firmware, the
generator and this table together. `just check-remote` sends these messages to the host build and checks what comes
back. The notes sent from the page do not go through the arpeggiator, which only plays the touch keys.

Checked in the host build and the ARM simulator, and the dump, program change and CC control were checked over USB on the synth. The step editor is checked in the browser and its control changes in the host build; it has not yet been tried on the synth with the page.

## Limits

Measured on the synth with eight notes held on each of the 96 presets, the audio interrupt uses
a median of 69 % of its time and at most 92 % (OBLIVION); no block took longer than its time. The
flash is on 8 wait states, so the voice loop, the effects chain and the reverb are copied to RAM
at start-up and run from there. If a block takes more than 92 % of its time, one voice is
dropped per block, a releasing one first and then the quietest, so that the main loop is never
starved; with eight notes on the heaviest presets a voice can drop out. Eight notes at once reach
0.85 to 0.92 of full scale; three notes 0.5 to 0.7. Saved tweaks are read from the EEPROM every
time a preset is chosen, about 7 ms. Keys held while the synth switches on are ignored until
released. A voice that is stolen glides to its new pitch.

# JT-4000 Micro Expanded firmware: a polyphonic performance synth with 112 presets

JT-4000 Micro Expanded is played like a piano. Eight voices, each two oscillators and a triangle sub,
pass through a velocity-aware resonant low-pass filter, a set of effects and a dark, damped reverb.
SELECT steps through 112 presets: 96 factory sounds in six banks and 16 USER slots in the seventh and last bank. Every button has two layers: a tap switches something, and holding the
button while turning SELECT sets how much. The output is mono.

```sh
just host      # in the desktop window, with sound
just flash     # on the synth
```

## Controls

| Control | Tap | Hold and turn SELECT |
|---|---|---|
| SELECT turn | Previous or next preset, 1 to 112, wrapping | |
| SELECT press | Tweaks back to the preset | See below |
| OSC | Next waveform: saw, square, triangle, sine, pulse, trapezoid, organ, fold, rect, PD saw | Detune: how wide the ensemble is |
| LFO | Motion on or off (vibrato and a slow filter breath) | Motion amount |
| FILTER | Filter envelope on or off | How far the filter opens |
| AMP | Envelope PAD, LEAD, PLUCK, SWELL, HIT, ORGAN, STAB or BOW (this also switches a custom envelope from the editor back to a shape) | Envelope time: attack and release, 0.25 to 4 times |
| ARP | Arpeggiator on or off (tap), latch on or off (hold about half a second) | Reverb amount and length |
| SETTINGS | PLAY or SEQ page | Octave, -2 to +2 |
| SETTINGS + touch key | Preset 1 to 16 of the current bank (1 to 16, 17 to 32, 33 to 48, 49 to 64, 65 to 80, 81 to 96, 97 to 112) | |
| SETTINGS held 0.6 s, nothing else touched | Opens the menu (see below) | |
| Touch keys | Play 16 notes from B2, or the notes of a scale (SCALE in the menu), or chords (CHORD) | |
| Cutoff and resonance | The analog filter and the voice filters | |

The display shows the preset number, its family, the octave and `LT` (latch) or `SQ`
(sequencer running). A `*` after the number marks a preset with tweaks. While you turn, it shows
the value. The lights of LFO and FILTER show that the function is on, ARP lights while the arpeggiator or
latch is on (on the SEQ page: while the sequence runs), and a button lights while it is held.

Holding SELECT shows what letting go does:

| Held | Does |
|---|---|
| Under 1 s | Back to the preset, as saved or else as it came |
| 1 to 3 s | Save the tweaks for this preset; they survive power-off |
| Over 3 s | Forget the saved tweaks, back to the factory sound |

**Latch** keeps notes sounding after you let go of the keys. The next touch, after all keys
were up, releases them and plays the new notes. Hold ARP for about half a second, without turning, to switch it
on or off. With the arpeggiator on, latch freezes the arpeggio: let go of the keys and it keeps going until you play new notes.

**Arpeggiator.** Tap ARP and the arpeggiator is on, in the mode you used last (UP the first time), at the rate and
number of octaves of the menu (1/16 and one octave at first). Hold a key and it repeats at once; hold several and they
play together as one arpeggio, lowest note first; let go and it stops. Tap ARP again to switch it off. The menu
(items 27 to 29) picks UP, DOWN, UP DOWN or RANDOM, the rate and the octaves.

## What the presets copy

The Pro 800 is a copy of the Sequential Prophet-600. The traits that carry over, and where
each lives in the code:

- **Two oscillators a voice.** Oscillator A and B are detuned against each other (the OSC hold),
  and B can sit a fifth or an octave above A (`interval`). A fifth or an octave on top is what
  opens a pad.
- **Eleven waveforms.** Both oscillators use the same shape (`wave`): saw, square, triangle and eight more. Sine is a
  pure tone. Pulse is a 25% pulse, thin and nasal. Trapezoid is a triangle with flattened tops. Organ adds the
  second and third harmonic, like three drawbars. Fold is a sine through a wavefolder, bright and metallic. Rectified
  is a sine with its lower half flipped up, an octave higher and hollow. Phase saw is a cosine read at a bent phase,
  a smooth, slightly resonant saw: the idea behind Casio's CZ synths. Supersaw is seven saws a voice, A and B and five
  more around the note, spread by DETUNE (the outer ones up to about 2 %): the fat sound of the late-90s trance synths.
  It needs three and a half times the oscillators, so use it with a voice limit (below): measured on the synth with
  every voice playing, the load is 91% with eight voices (the synth starts shedding), 81% with six, 61% with four and
  51% with three, against 64% for eight voices of saw. The three first ones keep their numbers, so
  saved patches sound as before. The new ones are plain formulas, not recordings of other synths: they take after
  the shapes, not the instruments. Only the square uses PWM. Sine, organ, fold, rectified and phase saw are read from
  tables (`wavetables.h`, written by `tools/gen_waves.py`). Measured on the synth with eight voices of preset 1
  and long notes, the load is 62% for saw and triangle, 73% for square, 72 to 77% for the new shapes, and the
  synth does not shed voices. The first version of organ and fold, worked out with sines, took 90% and 85% and made
  it shed, which is why they are tables now.
- **A voice limit and a mono mode.** `voices` is how many notes can sound at once: 0 is all eight, 1 is mono, 2 to 7
  are for heavy shapes. Mono plays the last note, slides to a new note while a key is held (with GLIDE, or the short
  slide that is always there) without a new attack, and goes back to the note still held when you let go of the
  newest. The limit is stored with the preset and set in the editor (Voices, in Motion and pitch); the synth's own
  menu does not have it. A voice outside a lower limit that is still ringing out is left alone.
- **A fat sound before any filtering.** Both oscillators are saws in most presets, with a sub.
- **A resonant low-pass filter with its own envelope.** The filter envelope either follows the
  amplitude (pads, brass swells) or decays by itself (`fdec`): that is the percussive bass,
  pizzicato and stab.
- **Poly-mod.** The filter envelope also bends the pitch of oscillator A (`pmod`): zaps that fall,
  brass that scoops up to the note, the beating of a bell.
- **Percussive, snappy envelopes next to slow pads.** Eight envelope shapes, and in the editor a full ADSR: attack,
  decay and release from 1 ms to 5 s and a sustain level (`ecustom`, `eatk`, `edec`, `esus`, `erel`). The eight shapes
  are presets for those four knobs. Factory presets use the shapes, so they sound as before; a saved tweak with a
  custom envelope keeps its four numbers.

The Prophet-600 had no pulse-width modulation, oscillator sync, noise source or effects. The JT-4000 Expanded
firmware adds them, per preset, in the menu (see below): they are what makes the string machines,
sync leads, breathy flutes and the chorus pads possible.

## Presets

The presets are in themes, bank by bank (SETTINGS + key 1 to 16 picks within a bank): bank 1 is pads, strings and brass, bank 2 is keys, bass and leads, bank 3 is retro 80s (string machines, pulse leads, chord keys, flutes, bass), bank 4 is dance (supersaw and acid), bank 5 is dream (warm, slow, with a long echo), bank 6 is cinematic (hits, drops, tension, frozen pads, choirs) with the effects (drone, shimmer, riser, impact, zap) at the end, and bank 7 holds the 16 USER slots.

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
| 19 | MARIMBA | KEY | An octave up, very short |
| 20 | VIBRAPH | KEY | A vibraphone: a pluck with a deep tremolo |
| 21 | E-PIANO | KEY | A tine electric piano: triangles with an octave, tremolo and chorus |
| 22 | CLAV | KEY | A clavinet-like pluck: a short pulse, a fast filter |
| 23 | JUNOKEYS | KEY | 80s chord keys: squares, a long soft pluck, light poly-mod |
| 24 | ORGAN | KEY | A drawbar-style organ: sub, octave, tremolo and a phaser |
| 25 | SUB BASS | BAS | Deep and steady |
| 26 | PLK BASS | BAS | The percussive Prophet bass |
| 27 | OCTBASS | BAS | Bass with an octave on top |
| 28 | REESE | BAS | Two wide saws and slow motion |
| 29 | SAWLEAD | LED | A saw lead with vibrato |
| 30 | SQRLEAD | LED | A square lead |
| 31 | SOLO 5TH | LED | Lead with a fifth on top |
| 32 | SYNC LD | LED | A hard-synced saw lead that sweeps with the filter envelope |
| 33 | PWM STR | RET | A string machine: PWM squares and a deep chorus |
| 34 | SOLINA | RET | The 70s string-ensemble sound: chorus, a phaser, a little tape wobble |
| 35 | 80S BRS | RET | The saw brass of the 80s: fast attack, a scoop, a chorus |
| 36 | SYNTHPOP | RET | Short squares on a soft echo: pop chords |
| 37 | CHOIR 80 | RET | A breathy ensemble: triangles, bowed attack, gentle drift |
| 38 | MEMORY | RET | A Juno-style chord pad with a rhythmic echo |
| 39 | DREAMKEY | RET | Soft 80s pluck keys on a big echo |
| 40 | SUNSET | RET | A soft, round horn pad, a fifth on top |
| 41 | FLUTE 70 | RET | A breathy 70s flute: triangles, noise, a little glide |
| 42 | WHISTLE | RET | A thin whistle lead with glide |
| 43 | PWM LEAD | RET | A pulse lead with a chorus and a little glide |
| 44 | NEON | RET | A soft triangle lead with a long echo |
| 45 | SYNTHWAV | RET | A synthwave bass: a falling filter, a chorus |
| 46 | NEON BAS | RET | A PWM square bass with glide |
| 47 | ARPKEYS | RET | Plucked triangles with a fifth, made for the arpeggiator |
| 48 | GALAXY | RET | A pad-lead hybrid: PWM, chorus, phaser, shimmer and drift |
| 49 | SUPERSAW | SUP | The trance chord: seven detuned saws a voice, a fast attack, four voices |
| 50 | TRNC LD | SUP | A lead with glide and a dark echo, three voices |
| 51 | HOOVER | SUP | The rave hoover as far as a sound like it can be built: wide supersaw, a pitch that scoops up from flat and a bit of drive |
| 52 | SUPERPAD | SUP | A slow supersaw pad with a fifth on top, shimmer and chorus |
| 53 | SUPR PLK | SUP | A plucked supersaw for arpeggios and sequences, with an echo |
| 54 | SUPERBAS | SUP | A bass of two detuned supersaw voices with a sub |
| 55 | SUPR STB | SUP | Short chord stabs with a falling filter |
| 56 | SUPR MON | SUP | A mono supersaw lead: one voice, slides between notes, cheap on the CPU |
| 57 | ACID 303 | ACD | The acid line: one saw, mono, slide, a filter envelope that opens wide and falls fast |
| 58 | ACID SQR | ACD | The same with the square wave: hollower and more nasal |
| 59 | RAVE ACD | ACD | Harder: more drive, a little fold and crush, a long echo |
| 60 | ACIDBASS | ACD | A heavy acid bass with a sub and a slower filter decay |
| 61 | SQUELCH | ACD | The filter envelope at its fastest and widest: all squelch |
| 62 | ACID LD | ACD | An acid lead with an octave on top, glide and a dotted echo |
| 63 | ACID SEQ | ACD | Short plucked notes for the step sequencer, with an echo |
| 64 | ACID SUB | ACD | A square with a heavy sub and a slow filter decay: the acid drone |
| 65 | VELVET | DRM | The big warm pad: soft squares, a little sub, calm motion |
| 66 | AMBER | DRM | Round triangles, slow bloom |
| 67 | HAZE | DRM | Very wide squares, nearly still |
| 68 | TAPE SEA | DRM | Lo-fi: dark squares, much motion, slow poly-mod drift, a hint of drive |
| 69 | MOONLIT | DRM | Airy triangles with a fifth on top, a long echo |
| 70 | LULLABY | DRM | A music box: triangles a fifth apart, a long echo |
| 71 | NOCTURNE | DRM | Soft plucked keys, a dark echo and a slow tremolo |
| 72 | CHOIR AH | DRM | An "ah" choir: triangles, bowed, a little breath, chorus |
| 73 | WHISPER | DRM | A breathy noise-and-triangle pad |
| 74 | MIRAGE | DRM | Triangles an octave apart, strong motion |
| 75 | DRIFT | DRM | A slowly moving pad with an unstable pitch |
| 76 | SLOWDIVE | DRM | A huge triangle wash with a hint of drive |
| 77 | ICE PAD | DRM | Triangles an octave apart, shimmer, cold |
| 78 | FROZEN | DRM | A long frozen pad: heavy shimmer, a dark echo |
| 79 | FADEOUT | DRM | The filter closes slowly, the echo repeats long |
| 80 | AFTERGLO | DRM | The big closing pad: long swell, the longest echo |
| 81 | BRAAM | CIN | A stacked-saw hit with a fifth: the blockbuster horn, a falling pitch |
| 82 | TRAILER | CIN | A big slow brass chord with drive and a wide chorus |
| 83 | STING | CIN | A short stab an octave up for a cut |
| 84 | DEEPHIT | CIN | A low square that drops in pitch, with fold-back distortion |
| 85 | SUBDROP | CIN | A pure sub that falls a long way |
| 86 | TENSION | CIN | A slow rise of wide saws with noise, a phaser and a rhythmic gate |
| 87 | MONOLITH | CIN | A huge dark sub drone with a hint of drive and fold |
| 88 | STRATOS | CIN | PWM squares with a chorus: a high-altitude string pad |
| 89 | GHOSTS | CIN | Wide squares with PWM, a phaser, noise and drifting pitch |
| 90 | WINDS | CIN | Mostly noise, a lot of motion and a phaser |
| 91 | OBLIVION | CIN | The big one: PWM, chorus, flanger, shimmer, a long echo |
| 92 | DRONE | FX | Dark, deep sub, long release, reverb held back |
| 93 | SHIMMER | FX | Triangles an octave apart, slow swell, large reverb |
| 94 | RISER | FX | A held key opens slowly over several seconds |
| 95 | IMPACT | FX | A low square with a hard start and a long tail |
| 96 | ZAP | FX | A pitch that falls fast: poly-mod |
| 97 to 112 | USER 01 to 16 | USR | A plain pad to build on. Edit it, then hold SELECT 1 to 3 s to save it in that slot |

**The dance bank (bank 4) is written from what the styles are made of, not from recordings of any synth, and it has not been heard on the synth yet: judge by ear.** The supersaw presets all set a voice limit (`PRESET_EX[]` next to `PRESET_FX[]`: custom envelope, voice limit), because a supersaw takes three and a half times the oscillators of any other shape: at four voices it takes about what eight voices of saw do. The acid presets are mono with a custom envelope. **What makes acid is RESONANCE**, which is a knob on the synth and not part of a preset: turn it up to about 70 % and move CUTOFF while you play a sequence with slides (overlap the notes: a note that starts while another is held slides to it without a new attack, and GLIDE sets how long). The velocity opens the filter too, so a hard note is an accent. The presets only set how far the filter envelope opens (`bright`, filter amount and decay). Measured on the synth with eight notes held on each preset of the dance bank, the audio interrupt uses 50 to 65 % on the supersaw presets (at most SUPERPAD, 65 %; SUPR MON, mono, 28 %) and 22 to 25 % on the acid ones, with no voice shed.

The first 32 (pads, strings, brass, keys, bass, leads and the effects) were written from the traits above, the dream presets from a brief for warm, dreamy, soft tones (squares and triangles only, long releases, reverb 55 to 65, a little or no sub so chords stay clear, and the echo carrying the space), and the cinematic and retro 80s presets for those styles. Some moved to another bank when the presets were put in themes. None of them has been heard on the synth: judge them by ear. Change
them in `PRESET[]` at the top of `main.c`; each row lists wave, detune, sub, envelope, time,
filter envelope amount, filter decay, poly-mod, interval, motion, reverb, drive, destroy, delay, delay time and delay feedback.
The effect fields (`PRESET_FX[]`, below it) are listed by slot: chorus, shimmer, tape wobble and so on. Presets that
are not named there have none.

`PRESET[]`, `PRESET_FX[]` and `PRESET_EX[]` are in slot order, the order in which the presets were written. A preset's **slot** is the number it had before the presets were put in themes. `ORDER[]` in `main.c` is the order you play them in: entry n is the slot of preset n. The slot decides where a preset's saved tweaks live in the EEPROM, so moving a preset in `ORDER[]` never moves anything you saved. The editor's `data.js` is generated from `ORDER[]`.

Some of the older presets got effects in this version where the effect is the character: TAPE PAD, TAPE SEA, JUNOKEYS and STRINGS
(chorus), SHIMMER, NEBULA, MOONLIT and MIRAGE (shimmer), the leads (glide and PWM), DRONE and DRIFT (drift and tape wobble) and a few more.
Set an effect to 0 in the menu to hear a preset as it was.

## Menu

Hold SETTINGS for about 0.6 s without turning SELECT or touching a key: the SETTINGS light stays on and the display shows the menu item with a bar (or a word) and its place, for example `08/27`. Turn SELECT to change the value, press SELECT for the next item, hold SELECT for half a second for the previous one, tap SETTINGS (or hold it again) to close. The keys keep playing while the menu is open.

**Items 1 to 23 belong to the preset.** A change shows the `*` on the play page, and SELECT held 1 to 3 s saves it with the other tweaks. Every effect is off at 0.

| # | Item | Does |
|---|---|---|
| 1 | DRIVE | Overdrive on every voice, after its filter: a soft clip with more gain as you turn up, lopsided so it adds even harmonics |
| 2 | DIST | The sound of an overdriven amplifier, on the whole mix: gain into two clipping stages, the first lopsided by a small bias (even harmonics, like a valve), the second pushing what is left toward a square, with the DC blocked. The gain grows with the square of the knob: the first half is crunch, the second half saturation, and the level comes down as the gain goes up. Chords grind into each other because it sits after the voices are summed. It sits between DRIVE (a soft clip on each voice) and DESTROY (a wavefolder, aliasing on purpose) |
| 3 | DST DARK | The speaker after DIST: a two-pole low-pass from 5.5 kHz (0, open) to 1 kHz (100, dark). It only does something while DIST is on |
| 4 | DESTROY | A wavefolder followed by a hard clip, on every voice after its filter. It aliases on purpose |
| 5 | CRUSH | Sample-rate and bit-depth reduction of the whole mix, from a hint of grit to a few kHz of sample rate and 5 bits |
| 6 | DELAY | Echo level |
| 7 | DLY TIME | Echo time, 60 ms to 250 ms |
| 8 | DLY FEED | Echo feedback, from one repeat to a long trail; the repeats go through a soft clip so they saturate |
| 9 | DLY DARK | A low-pass in the echo's feedback: every repeat gets duller, like tape |
| 10 | TAPE | Tape wow and flutter: a slow pitch drift on every note (up to about 7 cents) and a wobble on the echo time |
| 11 | CHORUS | A three-tap ensemble chorus. The output is mono, so it thickens and shimmers rather than widening |
| 12 | FLANGER | A short swept delay with feedback |
| 13 | PHASER | Four all-pass stages swept from 250 Hz to 2.3 kHz, with feedback |
| 14 | TREMOLO | The level wobbles at eighth notes of the tempo |
| 15 | SHIMMER | Octave-up grains of the signal go into the reverb and, a little, back into the echo line. Needs reverb: below 30 % of reverb mix it raises it to 30 % |
| 16 | LIMIT | A master limiter: the ceiling goes down and the gain up as you turn it, so chords are level and pads glued together |
| 17 | NOISE | White noise mixed into every voice before its filter: breath, wind, air |
| 18 | PWM | Pulse-width modulation of the square wave (squares only): the string-machine sound |
| 19 | SYNC | Oscillator B is hard-synced to A and swept upward by the filter envelope: the tearing sync-lead sound |
| 20 | DRIFT | Slow random pitch and cutoff wander per voice: an analog feel |
| 21 | GLIDE | Portamento, 15 ms to 1.5 s. Every new note slides from the last one |
| 22 | GATE | A rhythmic gate in sixteenths of the tempo (a fixed pattern, `x.xx.xx.x.xx.x.x`): the steps that are off drop in level, with a 3 ms glide so nothing clicks. It follows the tempo of the SEQ page |
| 23 | RING | Ring modulation by a sine a little over the last note's pitch (a ratio of 1.41, so the sidebands are not harmonic): bells, metal and sci-fi. 0 is off |

**Items 24 to 29 are for playing and are not part of a preset.** They are kept in the setup record and survive power-off.

| # | Item | Does |
|---|---|---|
| 24 | SCALE | OFF, MAJOR, MINOR, DORIAN, LYDIAN, PHRYGIAN, MAJ PENT, MIN PENT or HARM MIN. With a scale chosen each of the 16 keys is the next note of that scale from the root, so every key sounds right |
| 25 | ROOT | The root note of the scale, C to B |
| 26 | CHORD | One key plays a chord: OCTAVE, FIFTH, FIFTH+OCT, MAJOR, MINOR, SUS4, MAJOR 7, MINOR 7, ADD 9, or TRIAD and SEVENTH which stack thirds inside the chosen scale |
| 27 | ARP | OFF, UP, DOWN, UP DOWN or RANDOM: the held or latched keys arpeggiate on the sequencer's tempo |
| 28 | ARP RATE | 1/8, 1/16, 1/32 or 1/16 triplet of the tempo |
| 29 | ARP OCT | 1, 2 or 3 octaves |

The arpeggiator plays the touch keys and also the notes that arrive over USB MIDI (the editor's keyboard and a DAW), together in one arpeggio. Latch combines with it: latch some keys or notes and the arpeggio keeps going. The tempo comes from the SEQ page (ARP hold and turn there). A chord uses up to four voices per key, so two held chord keys leave four. In arpeggiator mode the keys play the key's lowest chord note only.

The setup record is saved when the menu closes and when you leave the SEQ page, and only if something changed. It stores the six playing settings, the tempo and the 16-step sequence, so **the sequence is now kept over power-off**. The play page shows `S` after the number when a scale is on and `A` when the arpeggiator is on.

**The 16 USER presets** start as a plain square pad. Switch to one, shape it with the buttons and the menu, then hold SELECT 1 to 3 s: it is saved in that slot and survives power-off. Holding SELECT over 3 s puts the slot back to the plain pad.

Saved tweaks are stored by slot (see Presets), so changing the order of the presets moves nothing that is saved. The slots of the supersaw and acid presets and the setup record sit after the first 96, so that nothing that was saved before they existed moved. Saved tweaks are stored as `CN07` records (the first 40 bytes of the patch, which fills the 48 bytes of a slot together with the 8 of the header). The fields after them, the distortion and its darkness, do not fit, so they are saved in a small `CX01` record of their own (16 bytes a slot, after the last preset slot). A preset saved before the distortion existed has no such record and keeps the factory value, which is 0: nothing saved earlier changes. `CN06` (39 bytes, before the voice limit) and `CN05` (34 bytes, before the ADSR fields) are still read; they come back with the envelope of their shape and all eight voices. Records older than that are ignored.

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
program change 0 to 111 selects a preset, CC 1 opens the filter and adds vibrato, channel and
poly aftertouch do the same. Notes played on the touch keys go out as USB MIDI. CC 20 to 100 belong
to the browser editor (see [Editor in the browser](#editor-in-the-browser)).

### MIDI clock

The firmware follows a MIDI clock from a DAW or a drum machine, over USB or on the JT-4000M's MIDI
socket. While ticks (24 a beat) arrive:

- the sequencer plays one step on every sixth tick, and the SEQ page reads `EXT RUN` or `EXT STOP` with the tempo it measures;
- **start** (FA) plays the sequence from step 1 on the next step tick, **continue** (FB) goes on from where it stopped, **stop** (FC) stops it, and a **song position** (F2) before a continue picks the step it starts from;
- the arpeggiator plays its notes on the ticks, at 1/8, 1/16, 1/32 or the 1/16 triplet;
- the tremolo and the rhythmic gate run at the measured tempo;
- ARP tap on the SEQ page still runs and stops the sequence, and a start made there waits for the next step tick.

When the clock starts after the sequencer was already running, the sequencer stops, unless a
start came within two seconds before it. Half a second without a tick returns the tempo to the
panel and stops the sequencer. A start, continue or stop with no clock at all works at the
panel's tempo. The tempo you set on the panel is not changed by a clock.

The clock is read in the audio interrupt, so a busy main loop (a save, the display) does not make it
drift; the other MIDI goes on to the main loop in a small ring. The method and its timing
constants are from the acid example of the upstream jt4000-sdk by Helge Sverre (MIT).
`just check-remote` runs a simulated DAW against it: steps at 120 and 90 BPM, start, stop, continue,
song position, a lost clock and the arpeggiator on four rates.

## Editor in the browser

`just editor` generates `editor/data.js` from `firmware/main.c` (presets, effect fields, envelopes, scales), serves
`editor/` on `localhost:8765` and opens it in Chrome. Web MIDI needs Chrome or Edge; Safari and Firefox do
not have it. Connect the synth by USB-C, click **Connect** and allow MIDI with SysEx.

The top bar holds the preset in a display-style readout (click it for a pop-up with all 112 presets in banks, or as a
heat map of every preset against every field, with search and family filters), the connection state, the load meter
and the port. A rail on the left switches between four screens, each with a lamp like the panel buttons: **Patch**
(every field as a knob, in sections like a synth panel), **Play** (scale, chord, arpeggiator), **Seq** (the step
editor) and **Inv** (what the firmware contains and which commits changed it). On Patch the lamp in a section title
is lit while something in it is on (the filter envelope, motion, any effect of that group). The Oscillators section
shows the eleven waveforms as small pictures to pick from; hover one for a description. The Amp envelope section
has attack, decay, sustain and release as four knobs (1 ms to 5 s, sustain in %) and the eight shapes as presets above
them: a preset fills the knobs, and turning a knob starts from that preset and marks the envelope as custom. Two small
pictures show the waveform that osc A, osc B and the sub make together and the amp envelope; hover them for the numbers. Cutoff
and resonance sit in the Filter section. They are the synth's physical knobs, so they
only do something in the simulator, and are dimmed without it.
Knobs turn when you drag them up or down (shift for fine steps); arrow keys and the mouse wheel work on a focused
knob, and a double-click sets the factory value of the preset, which is also marked by the amber dot on the ring.
A playable keyboard sits at the bottom: **Piano** is a chromatic keyboard over several octaves (the computer keys A to
; and W E T Y U O P play from C4, shifted by the octave buttons); **Synth keys** is the 16 touch keys with scale and
chord applied. Without a synth it works offline and nothing is sent.

The **Simulator** button runs the firmware itself in the page, so you can hear the presets and the sequencer without
the synth. It is the same source as the synth, built for WebAssembly (`make wasm`, with `core/host/host.c`
in place of the drivers) and run in an AudioWorklet by `editor/sim-worklet.js`. The editor talks to it with the
same control changes and dumps as to the real synth, so every control, the step editor and the keyboard work on it.
The synth's display shows in the bottom corner, with two knobs for cutoff and resonance. Not the real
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
| CC 20 to 53 | The first 34 bytes of the patch in struct order: `CORE_FIELDS`, then `FX_FIELDS` |
| CC 62 to 66 | `ENV_FIELDS`: custom envelope on (0 or 1), attack, decay, sustain, release (0 to 100; times are 1 ms to 5 s on a log scale) |
| CC 67 | `POLY_FIELDS`: the voice limit, 0 (all eight) to 8; 1 is mono |
| CC 68, 69 | `DIST_FIELDS`: the distortion and its speaker darkness, 0 to 100 |
| CC 54 to 59 | Scale, root, chord, arp, arp rate, arp octaves |
| CC 60 | Tempo minus 60 |
| CC 61 | Sequencer: 64 or more runs, below 64 stops |
| CC 70 to 85 | Steps 1 to 16: 0 is a rest, else the pitch plus 13 |
| CC 100 | 1 send a dump, 2 save the tweaks of this preset, 3 forget them, 4 save the playing settings and the sequence |
| Program change | Preset 0 to 111 |
| Dump `F0 7D 02` | Preset, 42 patch bytes, six playing settings, tempo minus 60, 16 steps, sequencer state, `F7` (71 bytes) |
| Load report `F0 7D 03` | Load, voices, shed, `F7` (7 bytes), four times a second whether or not anything changed. Load is the longest block of the last 250 ms in % of the time a block has, 0 to 127; over 100 means a block ran late. Voices is 0 to 8. Shed is 1 while the synth cuts releases short because the load is high. |

Values above a field's range are clamped. The field order and the 40 bytes are checked at build time
(`_Static_assert` in `main.c`) and by `tools/editor_data.py`, so a new field must be added to the firmware, the
generator and this table together. `just check-remote` sends these messages to the host build and checks what comes
back. The notes sent from the page go through the arpeggiator when it is on, like the touch keys; latch is a button on the synth and has no control in the page.

Checked in the host build and the ARM simulator, and the dump, program change and CC control were checked over USB on the synth. The step editor is checked in the browser and its control changes in the host build; it has not yet been tried on the synth with the page.

## Limits

Measured on the synth with eight notes held on each of the 96 presets that were there then (the 80 factory presets and the 16 USER slots; the dance bank limits its voices and was not part of that run), the audio interrupt uses
a median of 69 % of its time and at most 92 % (OBLIVION); no block took longer than its time. The
flash is on 8 wait states, so the voice loop, the effects chain and the reverb are copied to RAM
at start-up and run from there. If a block takes more than 92 % of its time, one voice is
dropped per block, a releasing one first and then the quietest, so that the main loop is never
starved; with eight notes on the heaviest presets a voice can drop out. Eight notes at once reach
0.85 to 0.92 of full scale; three notes 0.5 to 0.7. Saved tweaks are read from the EEPROM every
time a preset is chosen, about 7 ms. Keys held while the synth switches on are ignored until
released. A voice that is stolen glides to its new pitch.

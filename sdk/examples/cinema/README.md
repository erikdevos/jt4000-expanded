# cinema: a polyphonic performance synth with 48 filmic presets

`cinema` is played like a piano. Eight voices, each two oscillators and a triangle sub,
pass through a velocity-aware resonant low-pass filter and a dark, damped reverb. SELECT steps
through 48 presets. Every button has two layers: a tap switches something, and holding the
button while turning SELECT sets how much. The output is mono.

```sh
just host cinema      # in the desktop window, with sound
just flash cinema     # on the synth
```

## Controls

| Control | Tap | Hold and turn SELECT |
|---|---|---|
| SELECT turn | Previous or next preset, 1 to 32, wrapping | |
| SELECT press | Tweaks back to the preset | See below |
| OSC | Saw, square or triangle | Detune: how wide the ensemble is |
| LFO | Motion on or off (vibrato and a slow filter breath) | Motion amount |
| FILTER | Filter envelope on or off | How far the filter opens |
| AMP | Envelope PAD, LEAD, PLUCK, SWELL, HIT, ORGAN, STAB or BOW | Envelope time: attack and release, 0.25 to 4 times |
| ARP | Latch on or off | Reverb amount and length |
| SETTINGS | PLAY or SEQ page | Octave, -2 to +2 |
| SETTINGS + touch key | Preset 1 to 16 of the current bank (1 to 16, 17 to 32 or 33 to 48) | |
| SETTINGS held 0.6 s, nothing else touched | Opens the menu (see below) | |
| Touch keys | Play 16 notes from B2 | |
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

Left out: oscillator sync, pulse-width modulation and a noise source, which the Prophet-600
did not have either.

## Presets

Bank 1 (SETTINGS + key 1 to 16) is orchestral, bank 2 is keys, bass, leads and effects, bank 3 is dream: warm, slow, with a long echo.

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
| 18 | BELL | KEY | A fifth apart, a pitch that settles: it beats like a bell |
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

The first 32 were written from the traits above and bank 3 from a brief for warm, dreamy, soft tones (squares and triangles only, long releases, reverb 55 to 65, a little or no sub so chords stay clear, and the echo carrying the space). None of them has been heard on the synth: judge them by ear. Change
them in `PRESET[]` at the top of `main.c`; each row lists wave, detune, sub, envelope, time,
filter envelope amount, filter decay, poly-mod, interval, motion, reverb, drive, destroy, delay, delay time and delay feedback.

## Menu

Hold SETTINGS for about 0.6 s without turning SELECT or touching a key: the SETTINGS light stays on and the display shows the menu item with a bar. Turn SELECT to change the value, press SELECT for the next item, tap SETTINGS (or hold it again) to close. The keys keep playing while the menu is open.

| Item | Range | Does |
|---|---|---|
| DRIVE | 0 to 100 | Overdrive on every voice, after its filter: a soft clip with more gain as you turn up, lopsided so it adds even harmonics. 0 is clean. |
| DESTROY | 0 to 100 | A wavefolder followed by a hard clip, on every voice after its filter. Lots of gain makes many folds and harmonics that are not harmonic, and it aliases on purpose. 0 is off. |
| DELAY | 0 to 100 | Echo level. 0 is off. |
| DLY TIME | 0 to 100 | Echo time, 60 ms to 250 ms. |
| DLY FEED | 0 to 100 | Echo feedback, from one repeat to a long trail. The repeats go through a soft clip, so they saturate instead of running away. |

SELECT press cycles DRIVE, DESTROY, DELAY, DLY TIME, DLY FEED. The echo runs at 16 kHz like the reverb, so the repeats are duller than the dry sound, and the reverb hears them. Changing DLY TIME while the echo rings makes the repeats glide in pitch and can click.

The menu items belong to the preset: each preset has its own defaults (drive on the bass, leads, IMPACT and TAPE PAD; echo on the leads, GLASS, BELL, MARIMBA, JUNOKEYS, PIZZ, ZAP, SHIMMER and TAPE PAD; DESTROY is off everywhere), a change shows the `*` on the play page, and SELECT held 1 to 3 s saves it with the other tweaks. Saved tweaks from an earlier version of the firmware are ignored, because the storage format changed (`CN04`).

These are checked in the simulator only, and not heard on the synth. DRIVE and DESTROY were first placed before the voice filter, where the cutoff removed the new harmonics and the user heard almost no difference; they now sit after it. In the simulator the share of energy above 3 kHz on a held chord rises from 0.10 to 0.23 with either one at 50. At that setting the two measured identical (the same bytes in the WAV) and the cause is not found, so whether DRIVE and DESTROY sound different from each other is open. The echo repeats were measured at the expected spacing, the echo line uses 8 KiB of RAM and the audio interrupt peaked at 59 % with eight voices before the last change to the effects.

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
and AMP keep their sound functions on this page. Patterns are not stored.

## MIDI

USB MIDI in: notes with velocity (lower velocity darkens the filter and lowers the level),
program change 0 to 31 selects a preset, CC 1 opens the filter and adds vibrato, channel and
poly aftertouch do the same. Notes played on the touch keys go out as USB MIDI.

## Limits

The audio interrupt uses about half of its time with eight voices held. Eight notes at once
reach 0.85 to 0.92 of full scale; three notes 0.5 to 0.7. Saved tweaks are read from the
EEPROM the first time a preset is chosen, about 7 ms. Keys held while the synth switches on are
ignored until released. A voice that is stolen glides to its new pitch.

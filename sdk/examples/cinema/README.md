# cinema: an eight-voice polysynth and step sequencer

`cinema` pairs a 16-step note sequencer with an eight-voice synth. Each voice layers two
slightly detuned sawtooths with a quiet triangle sub, then passes through a velocity-aware
resonant low-pass filter. The default LEAD envelope blooms slowly; PAD has a slower attack
and longer release. A slow filter LFO and dark, damped reverb add movement without stereo
effects; the instrument's output is mono.

Build and run it in the desktop window:

```sh
just host cinema
```

Build and flash it to the JT-4000:

```sh
just flash cinema
```

## Controls

| Control | Does |
|---|---|
| OSC | Cycle saw, square and triangle |
| LFO | Toggle delayed-onset vibrato |
| FILTER | Toggle the filter envelope |
| AMP | Cycle PAD, LEAD and PLUCK envelopes |
| ARP | Toggle root-follow: the sequence transposes to the last touch key played |
| SETTINGS | Switch between PLAY and EDIT |
| Touch keys in PLAY | Play up to eight live notes |
| Touch keys in EDIT | Select one of the 16 sequence steps |
| SELECT turn in PLAY | Set tempo from 60 to 180 BPM |
| SELECT turn in EDIT | Change the selected step by semitones |
| SELECT press in PLAY | Start or stop the sequence |
| SELECT press in EDIT | Toggle the selected step between a note and a rest |
| Cutoff and resonance knobs | Shape the analog filter and voice filters after moving the knobs |
| USB MIDI velocity | Lower velocity darkens the filter and reduces level |
| USB MIDI CC 1 | Open the filter and increase vibrato with the mod wheel |
| USB MIDI aftertouch | Open the filter and add vibrato with channel or poly pressure |

The sequence continues while editing. A step stores a pitch relative to C4; the default
pattern leaves several rests. Turning SELECT on a rest creates a C4 step; further turns
change its pitch. SELECT toggles that step back to a rest. SETTINGS returns to PLAY.
The filter tracks keyboard pitch, and each voice has slightly different tuning, cutoff and
envelope timing. Reusing an already-held voice glides gently to its new note. Touch-key
notes use a fixed velocity; MIDI input carries velocity and supports mod wheel and
aftertouch. Pattern edits reset at power-off.

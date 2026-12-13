/* JT-4000 Expanded: an eight-voice polyphonic performance synth with filmic presets, played like a piano.
 *
 * Every function has two layers. A tap switches or cycles; holding the button and turning
 * SELECT sets how much. The display shows the value while you turn.
 *
 *   touch keys       play (PLAY page); choose a step (SEQ page)
 *   SELECT turn      previous / next preset of 96 (PLAY); pitch of the step (SEQ)
 *   SELECT press     tweaks back to the preset (PLAY); step on/off (SEQ)
 *   SELECT hold      under 1 s reset, 1 to 3 s save the tweaks for this preset, over 3 s factory
 *   OSC              tap: saw / square / triangle.   hold + turn: detune
 *   LFO              tap: motion on/off.             hold + turn: motion amount
 *   FILTER           tap: filter envelope on/off.    hold + turn: filter envelope amount
 *   AMP              tap: PAD LEAD PLUCK SWELL HIT.  hold + turn: envelope time
 *   ARP              tap: arpeggiator on/off (PLAY) or run/stop (SEQ).  hold: latch (PLAY).  hold + turn: reverb (PLAY) or tempo (SEQ)
 *   SETTINGS         tap: PLAY / SEQ page.           hold + turn: octave.  hold + key: preset in this bank of 16
 *                    hold 0.6 s alone: the menu, 29 items: DRIVE DIST DST DARK DESTROY CRUSH DELAY DLY TIME DLY FEED
 *                    DLY DARK TAPE CHORUS FLANGER PHASER TREMOLO SHIMMER LIMIT NOISE PWM SYNC DRIFT
 *                    GLIDE GATE RING (these belong to the preset) and SCALE ROOT CHORD ARP ARP RATE ARP OCT
 *                    (these are kept in the setup record). Tap closes it. In it, SELECT turn sets the
 *                    value, SELECT press the next item, SELECT held half a second the previous one
 *   cutoff/resonance the analog filter, and the voice filters
 *   USB MIDI         notes, velocity, program change (preset), CC1 mod wheel, aftertouch, and
 *                    the editor's control changes and state dump (see "remote control" below)
 *
 * The sequencer is empty and stopped at power-on. It plays with the current preset. The setup
 * record keeps the scale, chord, arpeggio, tempo and sequence over power-off.
 */
#include "jt4000.h"
#include "jt_dsp.h"
#include "wavetables.h"

#define SR ((float)JT_SAMPLE_RATE)
#define VOICES 8
#define STEPS 16
#define SEQ_OWNER 1000
#define ARP_OWNER 1100
#define KEY_OWNER(k, j) (200 + (j) * 16 + (k))      /* up to four notes per key: a chord */
#define REST_STEP (-128)
/* Seven banks of 16, SETTINGS + a key picks within a bank: pads, strings and brass; keys, bass and leads; retro 80s;
 * dance (supersaw and acid); dream; cinematic and effects; and the 16 USER slots. ORDER[] below puts the presets in
 * that order. PRESET[] holds the 96 factory sounds in the order they were written (the slot order), and
 * table_index() turns a preset number into its place in it. */
#define FACTORY 96              /* entries of PRESET[]: the 96 factory sounds, in slot order */
#define PRESETS 112
#define LEGACY_PRESETS 96       /* the presets that the earlier firmware had; the setup record follows them */
#define USER_FIRST 80
#define USER_LAST 95
#define BANK 16
/* The record tags (CN, CS) are from the firmware's first name, Cinema. They stay as they are, so that
 * everything saved on a synth is still read after the rename. */
#define SAVE_TAG JT_TAG('C', 'N', '0', '7')
#define SAVE_TAG_V6 JT_TAG('C', 'N', '0', '6')     /* the layout before the voice limit: 39 bytes, still read */
#define V6_BYTES 39
#define SAVE_TAG_V5 JT_TAG('C', 'N', '0', '5')     /* the layout before the ADSR fields: 34 bytes, still read */
#define V5_BYTES 34
#define SAVE_STRIDE 48          /* bytes of EEPROM per preset: 40 of patch + 8 of record header, no room left */
#define SAVED_BYTES 40          /* the patch bytes a CN07 record holds: the first 40 fields */
#define SETUP_AT (LEGACY_PRESETS * SAVE_STRIDE)     /* one more record after the first 96 presets: scale, arp, tempo, sequence */
#define SETUP_TAG JT_TAG('C', 'S', '0', '1')
/* The fields after the first 40 (the distortion) do not fit in the 48 byte slots, so they have a small record of
 * their own after the last slot: tag CX01, a slot per preset slot. A preset saved before they existed has no such
 * record, and then they keep the factory value. */
#define EXTRA_AT (SETUP_AT + (PRESETS - LEGACY_PRESETS + 1) * SAVE_STRIDE)
#define EXTRA_STRIDE 16
#define EXTRA_TAG JT_TAG('C', 'X', '0', '1')

/* The order the presets are played in. A preset number is a position in ORDER[]; the entry is the preset's slot,
 * the number it had before the presets were put in themes: the place of its sound in PRESET[] (through
 * table_index) and of its saved tweaks in the EEPROM (through save_at). The slots never change, so reordering
 * the presets moves nothing that is saved. Slots 80 to 95 are the USER slots. */
static const uint8_t ORDER[PRESETS] = {
    /* Pads, strings, brass */
    0, 1, 2, 3, 4, 5, 6, 7,   /* WARM PAD, DAWN, DUSK, TAPE PAD, FIFTHS, NEBULA, STRINGS, MELLOFLT */
    8, 9, 10, 11, 12, 13, 14, 15,   /* CELLOS, VIOLINS, PIZZ, BRASS, FANFARE, SWELLBRS, STABS, HORNS */
    /* Keys, bass, leads */
    16, 17, 19, 73, 72, 70, 18, 71,   /* GLASS, BELL, MARIMBA, VIBRAPH, E-PIANO, CLAV, JUNOKEYS, ORGAN */
    20, 21, 22, 23, 24, 25, 26, 68,   /* SUB BASS, PLK BASS, OCTBASS, REESE, SAWLEAD, SQRLEAD, SOLO 5TH, SYNC LD */
    /* Retro 80s */
    64, 65, 66, 67, 37, 38, 42, 44,   /* PWM STR, SOLINA, 80S BRS, SYNTHPOP, CHOIR 80, MEMORY, DREAMKEY, SUNSET */
    74, 75, 69, 45, 76, 77, 78, 79,   /* FLUTE 70, WHISTLE, PWM LEAD, NEON, SYNTHWAV, NEON BAS, ARPKEYS, GALAXY */
    /* Dance: supersaw and acid */
    96, 97, 98, 99, 100, 101, 102, 103,   /* SUPERSAW, TRNC LD, HOOVER, SUPERPAD, SUPR PLK, SUPERBAS, SUPR STB, SUPR MON */
    104, 105, 106, 107, 108, 109, 110, 111,   /* ACID 303, ACID SQR, RAVE ACD, ACIDBASS, SQUELCH, ACID LD, ACID SEQ, ACID SUB */
    /* Dream */
    32, 34, 36, 33, 35, 41, 63, 60,   /* VELVET, AMBER, HAZE, TAPE SEA, MOONLIT, LULLABY, NOCTURNE, CHOIR AH */
    54, 40, 46, 43, 55, 57, 39, 47,   /* WHISPER, MIRAGE, DRIFT, SLOWDIVE, ICE PAD, FROZEN, FADEOUT, AFTERGLO */
    /* Cinematic and FX */
    48, 49, 52, 50, 51, 53, 56, 62,   /* BRAAM, TRAILER, STING, DEEPHIT, SUBDROP, TENSION, MONOLITH, STRATOS */
    58, 61, 59, 27, 31, 28, 29, 30,   /* GHOSTS, WINDS, OBLIVION, DRONE, SHIMMER, RISER, IMPACT, ZAP */
    /* USER */
    80, 81, 82, 83, 84, 85, 86, 87,   /* USER 01, USER 02, USER 03, USER 04, USER 05, USER 06, USER 07, USER 08 */
    88, 89, 90, 91, 92, 93, 94, 95,   /* USER 09, USER 10, USER 11, USER 12, USER 13, USER 14, USER 15, USER 16 */
};

static inline int slot_of(int preset) { return ORDER[preset]; }
static inline int is_user(int preset) { return ORDER[preset] >= USER_FIRST && ORDER[preset] <= USER_LAST; }
static inline int table_index(int preset) { int s = ORDER[preset]; return s > USER_LAST ? s - 16 : s; }   /* not for USER slots */

/* Where a preset's saved tweaks live in the EEPROM, by slot. The slots from 96 on have no room before the setup record, so they follow it. */
static inline uint16_t save_at(int preset) {
    int s = ORDER[preset];
    return (uint16_t)(s < LEGACY_PRESETS ? s * SAVE_STRIDE : SETUP_AT + (s - LEGACY_PRESETS + 1) * SAVE_STRIDE);
}
static inline uint16_t extra_at(int preset) { return (uint16_t)(EXTRA_AT + ORDER[preset] * EXTRA_STRIDE); }

/* The first three keep their numbers, so every saved patch sounds as it did. The rest are shapes from other synths:
 * a sine (the FM and additive sounds), a narrow pulse (the nasal pulse of mono leads), a trapezoid (a triangle with
 * flattened tops), an organ (three sine harmonics), a folded sine (the west-coast wavefolder), a rectified sine
 * (an octave up and hollow), a phase-distortion saw (the idea behind Casio's CZ series) and a supersaw: seven saws
 * a voice, spread around the note by DETUNE. That is three and a half times the oscillators of any other shape, which
 * is what the voice limit of the patch (`voices`) is for. */
enum { WAVE_SAW, WAVE_SQUARE, WAVE_TRIANGLE, WAVE_SINE, WAVE_PULSE, WAVE_TRAP, WAVE_ORGAN, WAVE_FOLD, WAVE_RECT, WAVE_PD, WAVE_SUPER, WAVES };
static const char *const WAVE_NAME[WAVES] = {"SAW", "SQUARE", "TRIANGLE", "SINE", "PULSE", "TRAPEZ", "ORGAN", "FOLD", "RECT", "PD SAW", "SUPER"};
enum { ENV_PAD, ENV_LEAD, ENV_PLUCK, ENV_SWELL, ENV_HIT, ENV_ORGAN, ENV_STAB, ENV_BOW, ENVS };

/* What a preset sets and the controls then change. One byte each.
 *
 * The Prophet-600 that the Pro 800 copies has two oscillators a voice, a resonant low-pass
 * filter with its own envelope, and "poly-mod": that envelope also bends the pitch of
 * oscillator A. The core fields reach for that: oscillator B at an interval (a fifth or
 * an octave up is what makes a pad sound open), a filter envelope that decays by itself
 * (percussive bass and pizzicato), and the pitch bend that rides on it (zaps, bells,
 * brass scoops). The effect fields come on top of that and are all 0 for "off". */
#define CORE_FIELDS \
    uint8_t wave, detune, sub, env, time; \
    uint8_t fenv_on, fenv_amt;      /* filter envelope, how far it opens */ \
    uint8_t fdec;                   /* 0: the filter follows the amplitude; else it decays alone, 1 fast to 100 slow */ \
    uint8_t pmod;                   /* poly-mod: pitch of oscillator A rides the decay. 50 none, over 50 starts sharp, under 50 starts flat. Needs fdec. */ \
    uint8_t interval;               /* oscillator B in semitones above A, plus 12: 12 unison, 19 a fifth, 24 an octave */ \
    uint8_t motion_on, motion;      /* vibrato and the slow filter breath */ \
    uint8_t rev;                    /* reverb amount and length */ \
    uint8_t drive;                  /* overdrive on every voice after its filter, 0 clean to 100 raw */ \
    uint8_t destroy;                /* fold-back and hard clipping on every voice after its filter, 0 off to 100 wrecked */ \
    uint8_t delay;                  /* echo level, 0 off */ \
    uint8_t dtime;                  /* echo time, 60 ms to 250 ms */ \
    uint8_t dfeed;                  /* echo feedback, 0 one repeat to 100 long */

#define FX_FIELDS \
    uint8_t dtone;                  /* echo darkness: a low-pass in the feedback, 0 bright */ \
    uint8_t wobble;                 /* tape wow and flutter: slow pitch drift on every note and on the echo time */ \
    uint8_t chorus;                 /* three-tap ensemble chorus */ \
    uint8_t flange;                 /* short swept delay with feedback */ \
    uint8_t phaser;                 /* four all-pass stages swept slowly */ \
    uint8_t tremolo;                /* level wobble, locked to the tempo */ \
    uint8_t crush;                  /* sample-rate and bit-depth reduction */ \
    uint8_t shimmer;                /* octave-up grains of the signal fed into the reverb */ \
    uint8_t limit;                  /* master limiter: a lower ceiling and some make-up gain */ \
    uint8_t noise;                  /* noise mixed into every voice before its filter */ \
    uint8_t pwm;                    /* pulse-width modulation of the square wave */ \
    uint8_t sync;                   /* oscillator B hard-synced to A and swept up by the filter envelope */ \
    uint8_t drift;                  /* slow random pitch and cutoff wander per voice */ \
    uint8_t glide;                  /* portamento time */ \
    uint8_t gate;                   /* a rhythmic gate that chops the sound in sixteenths of the tempo */ \
    uint8_t ring;                   /* ring modulation by a sine a little over the last note's pitch: bells and metal */

/* The amplitude envelope. A preset names one of the eight shapes in `env`; these fields let the editor shape it
 * freely. With ecustom 0 the shape is used as it is. With 1 the four values are used: attack, decay and release on
 * a log scale from 1 ms (0) to 5 s (100), sustain as a percentage. `time` still stretches attack and release.
 * Factory presets leave all five at 0, so they sound as before. */
#define ENV_FIELDS \
    uint8_t ecustom;                /* 0: the shape in `env`; 1: the four values below */ \
    uint8_t eatk, edec, esus, erel; /* attack, decay, sustain, release */

/* How many notes can sound at once. 0 is all eight; 1 is a mono synth (the last note wins, a new note while one is
 * held slides to it and the envelope keeps going, and letting go of it goes back to the note still held), 2 to 7 are
 * for the shapes that cost a lot: a supersaw with four voices takes about what eight voices of anything else do. */
#define POLY_FIELDS \
    uint8_t voices;

/* Distortion: the sound of an overdriven amplifier, on the summed voices. DRIVE is a soft clip on each voice and
 * DESTROY wrecks it; this one is in between: two stages of clipping, a little lopsided like a valve, then a
 * speaker-like roll-off. These two fields come last, after the 40 that the saved records hold, so that every record
 * saved before them still reads (see EXTRA_AT). */
#define DIST_FIELDS \
    uint8_t dist;                   /* amplifier gain into two clipping stages, 0 off to 100 saturated */ \
    uint8_t distdark;               /* the speaker: a two-pole low-pass after the clipping, 0 open (5.5 kHz) to 100 dark (1 kHz) */

typedef struct { CORE_FIELDS } core_t;
typedef struct { FX_FIELDS } fx_t;
typedef struct { ENV_FIELDS } envf_t;
typedef struct { CORE_FIELDS FX_FIELDS ENV_FIELDS POLY_FIELDS DIST_FIELDS } patch_t;
typedef struct { ENV_FIELDS POLY_FIELDS DIST_FIELDS } ex_t;     /* what a factory preset may set besides core and fx: a custom ADSR, a voice limit, distortion */
_Static_assert(SETUP_AT + (PRESETS - LEGACY_PRESETS + 1) * SAVE_STRIDE <= JT_STORE_SIZE, "the saved tweaks must fit in the EEPROM");
_Static_assert(SAVED_BYTES + 8 <= SAVE_STRIDE, "a patch and its record header must fit in one EEPROM slot");
_Static_assert(sizeof(patch_t) >= SAVED_BYTES, "the patch holds at least the bytes of the CN07 record");
_Static_assert(sizeof(patch_t) - SAVED_BYTES + 8 <= EXTRA_STRIDE, "the fields after the CN07 record and their header must fit in one extras slot");
_Static_assert(EXTRA_AT + PRESETS * EXTRA_STRIDE <= JT_STORE_SIZE, "the extras records must fit in the EEPROM");
_Static_assert(sizeof(core_t) + sizeof(fx_t) == V5_BYTES, "the 34 byte layout of the earlier firmware");
_Static_assert(sizeof(core_t) + sizeof(fx_t) + sizeof(envf_t) == V6_BYTES, "the 39 byte layout of the firmware before the voice limit");

typedef struct {
    const char *name;               /* at most 8 characters: it is drawn 16 pixels high */
    core_t core;
    int8_t bright;                  /* shifts the voice filters, in semitones of cutoff */
} preset_t;

/* Families, in order: PAD 1-6, STR 7-11, BRS 12-16, KEY 17-20, BAS 21-24, LED 25-27, FX 28-32, DRM 33-48,
 * CIN 49-64 (cinematic), RET 65-80 (retro 80s), USR 81-96 (your own sounds), SUP 97-104 (supersaw), ACD 105-112 (acid).
 * Written from what defines the Pro 800 and without hearing them on the synth: judge by ear. */
static const preset_t PRESET[FACTORY] = {
    /* name        wave           det sub env        time fe  fa  fd  pm  int mo  mm  rev drv dst dly dt  df  bright */
    {"WARM PAD", {WAVE_SQUARE, 50, 45, ENV_PAD, 50, 1, 40, 0, 50, 12, 1, 30, 60, 0, 0, 0, 0, 0}, 0},
    {"DAWN",     {WAVE_SAW, 60, 15, ENV_SWELL, 55, 1, 60, 0, 50, 12, 1, 20, 60, 0, 0, 0, 0, 0}, 6},
    {"DUSK",     {WAVE_SQUARE, 45, 80, ENV_PAD, 65, 1, 20, 70, 49, 12, 1, 15, 55, 15, 0, 0, 0, 0}, -9},
    {"TAPE PAD", {WAVE_SQUARE, 35, 30, ENV_PAD, 60, 1, 25, 80, 48, 12, 1, 85, 55, 25, 0, 25, 65, 40}, -6},
    {"FIFTHS",   {WAVE_SAW, 40, 0, ENV_PAD, 55, 1, 35, 0, 50, 19, 1, 25, 65, 0, 0, 0, 0, 0}, 4},
    {"NEBULA",   {WAVE_TRIANGLE, 30, 0, ENV_SWELL, 70, 1, 30, 0, 50, 12, 1, 75, 65, 0, 0, 0, 0, 0}, 2},

    {"STRINGS",  {WAVE_SAW, 70, 20, ENV_LEAD, 55, 1, 30, 0, 50, 12, 1, 60, 50, 0, 0, 0, 0, 0}, 6},
    {"MELLOFLT", {WAVE_TRIANGLE, 15, 0, ENV_BOW, 45, 1, 20, 75, 51, 12, 1, 70, 75, 0, 0, 0, 0, 0}, 8},
    {"CELLOS",   {WAVE_SAW, 40, 70, ENV_BOW, 55, 1, 35, 0, 50, 12, 1, 15, 55, 0, 0, 0, 0, 0}, -5},
    {"VIOLINS",  {WAVE_SAW, 50, 0, ENV_BOW, 45, 1, 30, 0, 50, 12, 1, 75, 55, 0, 0, 0, 0, 0}, 10},
    {"PIZZ",     {WAVE_SQUARE, 20, 20, ENV_PLUCK, 35, 1, 65, 20, 50, 12, 0, 50, 35, 10, 0, 25, 40, 25}, 2},

    {"BRASS",    {WAVE_SAW, 25, 40, ENV_LEAD, 40, 1, 85, 0, 50, 12, 1, 15, 35, 15, 0, 0, 0, 0}, -4},
    {"FANFARE",  {WAVE_SAW, 30, 40, ENV_LEAD, 30, 1, 90, 12, 42, 12, 1, 20, 40, 20, 0, 0, 0, 0}, -2},
    {"SWELLBRS", {WAVE_SAW, 35, 20, ENV_SWELL, 35, 1, 95, 0, 50, 12, 1, 20, 50, 0, 0, 0, 0, 0}, -2},
    {"STABS",    {WAVE_SAW, 30, 30, ENV_STAB, 40, 1, 85, 20, 44, 12, 0, 50, 35, 25, 0, 0, 0, 0}, 0},
    {"HORNS",    {WAVE_SQUARE, 15, 30, ENV_LEAD, 45, 1, 75, 0, 50, 19, 1, 20, 45, 10, 0, 0, 0, 0}, -2},

    {"GLASS",    {WAVE_TRIANGLE, 20, 0, ENV_PLUCK, 60, 1, 50, 40, 52, 12, 1, 30, 75, 0, 0, 30, 45, 35}, 12},
    {"BELL",     {WAVE_TRIANGLE, 10, 0, ENV_PLUCK, 75, 1, 40, 60, 58, 19, 0, 50, 80, 0, 0, 30, 50, 40}, 10},
    {"JUNOKEYS", {WAVE_SQUARE, 40, 20, ENV_PLUCK, 65, 1, 45, 55, 52, 12, 1, 45, 55, 15, 0, 30, 60, 35}, 3},
    {"MARIMBA",  {WAVE_TRIANGLE, 5, 60, ENV_PLUCK, 30, 1, 30, 15, 50, 24, 0, 50, 40, 0, 0, 25, 30, 25}, 4},

    {"SUB BASS", {WAVE_SAW, 10, 100, ENV_ORGAN, 50, 1, 60, 22, 50, 12, 0, 50, 10, 20, 0, 0, 0, 0}, -12},
    {"PLK BASS", {WAVE_SAW, 20, 70, ENV_PLUCK, 40, 1, 80, 18, 52, 12, 0, 50, 15, 35, 0, 0, 0, 0}, -6},
    {"OCTBASS",  {WAVE_SAW, 30, 50, ENV_STAB, 40, 1, 70, 25, 50, 24, 0, 50, 15, 40, 0, 0, 0, 0}, -6},
    {"REESE",    {WAVE_SAW, 100, 60, ENV_ORGAN, 50, 0, 40, 0, 50, 12, 1, 80, 20, 55, 0, 0, 0, 0}, -10},

    {"SAWLEAD",  {WAVE_SAW, 30, 30, ENV_LEAD, 30, 1, 60, 0, 50, 12, 1, 60, 40, 40, 0, 25, 40, 30}, 4},
    {"SQRLEAD",  {WAVE_SQUARE, 20, 20, ENV_LEAD, 25, 1, 50, 0, 50, 12, 1, 30, 35, 50, 0, 25, 40, 30}, 2},
    {"SOLO 5TH", {WAVE_SAW, 25, 20, ENV_LEAD, 30, 1, 55, 0, 50, 19, 1, 40, 40, 35, 0, 30, 45, 40}, 4},

    {"DRONE",    {WAVE_SAW, 30, 90, ENV_SWELL, 65, 0, 30, 0, 50, 12, 1, 70, 60, 30, 0, 0, 0, 0}, -14},
    {"RISER",    {WAVE_SAW, 90, 0, ENV_SWELL, 85, 1, 100, 0, 50, 12, 1, 60, 55, 20, 0, 0, 0, 0}, -8},
    {"IMPACT",   {WAVE_SQUARE, 10, 100, ENV_HIT, 50, 1, 90, 0, 50, 12, 0, 50, 70, 60, 0, 0, 0, 0}, -10},
    {"ZAP",      {WAVE_SAW, 20, 20, ENV_PLUCK, 30, 1, 90, 10, 90, 12, 0, 50, 50, 30, 0, 35, 35, 45}, 6},
    {"SHIMMER",  {WAVE_TRIANGLE, 40, 0, ENV_SWELL, 70, 1, 40, 0, 50, 24, 1, 90, 65, 0, 0, 25, 70, 45}, 8},

    {"VELVET",   {WAVE_SQUARE,   45, 20, ENV_PAD, 55, 1, 35, 0, 50, 12, 1, 30, 65, 0, 0, 25, 55, 35}, -3},
    {"TAPE SEA", {WAVE_SQUARE,   35, 10, ENV_SWELL, 65, 1, 20, 80, 48, 12, 1, 80, 60, 15, 0, 40, 70, 50}, -6},
    {"AMBER",    {WAVE_TRIANGLE, 35, 15, ENV_PAD, 60, 1, 30, 0, 50, 12, 1, 40, 65, 0, 0, 30, 60, 40}, 0},
    {"MOONLIT",  {WAVE_TRIANGLE, 25, 0, ENV_SWELL, 65, 1, 25, 0, 50, 19, 1, 50, 65, 0, 0, 35, 80, 45}, 4},
    {"HAZE",     {WAVE_SQUARE,   70, 0, ENV_SWELL, 70, 1, 15, 0, 50, 12, 1, 15, 65, 0, 0, 20, 50, 30}, -2},
    {"CHOIR 80", {WAVE_TRIANGLE, 30, 0, ENV_BOW, 55, 1, 20, 75, 51, 12, 1, 55, 65, 0, 0, 25, 65, 35}, 3},
    {"MEMORY",   {WAVE_SQUARE,   40, 10, ENV_PAD, 55, 1, 40, 0, 50, 12, 1, 35, 60, 0, 0, 45, 65, 45}, 2},
    {"FADEOUT",  {WAVE_TRIANGLE, 30, 0, ENV_SWELL, 75, 1, 20, 85, 49, 12, 1, 50, 60, 0, 0, 40, 85, 55}, -3},
    {"MIRAGE",   {WAVE_TRIANGLE, 40, 0, ENV_SWELL, 70, 1, 30, 0, 50, 24, 1, 85, 65, 0, 0, 35, 75, 45}, 6},
    {"LULLABY",  {WAVE_TRIANGLE, 10, 0, ENV_PLUCK, 75, 1, 30, 55, 52, 19, 0, 50, 65, 0, 0, 55, 60, 50}, 8},
    {"DREAMKEY", {WAVE_SQUARE,   35, 10, ENV_PLUCK, 70, 1, 40, 55, 52, 12, 1, 40, 60, 0, 0, 50, 70, 50}, 2},
    {"SLOWDIVE", {WAVE_TRIANGLE, 85, 0, ENV_SWELL, 70, 1, 20, 0, 50, 12, 1, 65, 65, 10, 0, 45, 75, 50}, -1},
    {"SUNSET",   {WAVE_SQUARE,   30, 20, ENV_LEAD, 50, 1, 50, 0, 50, 19, 1, 25, 60, 0, 0, 30, 55, 35}, -2},
    {"NEON",     {WAVE_TRIANGLE, 20, 10, ENV_LEAD, 50, 1, 45, 0, 50, 12, 1, 55, 55, 0, 0, 55, 70, 55}, 5},
    {"DRIFT",    {WAVE_SQUARE,   50, 15, ENV_PAD, 60, 1, 30, 85, 47, 12, 1, 75, 65, 0, 0, 35, 60, 40}, -5},
    {"AFTERGLO", {WAVE_TRIANGLE, 55, 0, ENV_SWELL, 75, 1, 15, 0, 50, 12, 1, 45, 65, 0, 0, 50, 90, 55}, 1},

    /* Bank 4, cinematic: hits and drops, tension, frozen and ghostly pads, choirs */
    {"BRAAM",    {WAVE_SAW, 55, 70, ENV_HIT, 70, 1, 85, 25, 58, 19, 0, 50, 55, 45, 10, 20, 40, 30}, -4},
    {"TRAILER",  {WAVE_SAW, 45, 60, ENV_LEAD, 75, 1, 80, 0, 50, 12, 1, 20, 65, 35, 0, 20, 60, 35}, -3},
    {"DEEPHIT",  {WAVE_SQUARE, 10, 100, ENV_HIT, 85, 1, 90, 35, 72, 12, 0, 50, 75, 30, 25, 25, 70, 40}, -12},
    {"SUBDROP",  {WAVE_TRIANGLE, 5, 100, ENV_HIT, 90, 1, 40, 60, 92, 12, 0, 50, 60, 15, 0, 0, 0, 0}, -14},
    {"STING",    {WAVE_SQUARE, 30, 20, ENV_STAB, 50, 1, 90, 15, 60, 24, 0, 50, 60, 20, 0, 35, 55, 40}, 2},
    {"TENSION",  {WAVE_SAW, 90, 0, ENV_SWELL, 95, 1, 100, 0, 50, 12, 1, 80, 60, 10, 0, 20, 60, 40}, -2},
    {"WHISPER",  {WAVE_TRIANGLE, 20, 0, ENV_SWELL, 80, 1, 20, 0, 50, 12, 1, 60, 70, 0, 0, 40, 75, 50}, 6},
    {"ICE PAD",  {WAVE_TRIANGLE, 40, 0, ENV_SWELL, 75, 1, 30, 0, 50, 24, 1, 45, 65, 0, 0, 30, 70, 45}, 8},
    {"MONOLITH", {WAVE_SQUARE, 25, 100, ENV_SWELL, 80, 0, 20, 0, 50, 12, 1, 50, 55, 40, 15, 0, 0, 0}, -12},
    {"FROZEN",   {WAVE_TRIANGLE, 55, 0, ENV_SWELL, 90, 1, 15, 0, 50, 12, 1, 70, 65, 0, 0, 45, 85, 55}, 5},
    {"GHOSTS",   {WAVE_SQUARE, 80, 0, ENV_SWELL, 85, 1, 30, 0, 50, 14, 1, 75, 65, 0, 0, 40, 75, 50}, 0},
    {"OBLIVION", {WAVE_SQUARE, 70, 40, ENV_SWELL, 85, 1, 50, 0, 50, 12, 1, 60, 70, 25, 0, 40, 80, 50}, -3},
    {"CHOIR AH", {WAVE_TRIANGLE, 35, 0, ENV_BOW, 60, 1, 25, 0, 50, 12, 1, 55, 70, 0, 0, 25, 60, 35}, 4},
    {"WINDS",    {WAVE_TRIANGLE, 10, 0, ENV_SWELL, 70, 1, 40, 0, 50, 12, 1, 85, 60, 0, 0, 20, 55, 30}, 3},
    {"STRATOS",  {WAVE_SQUARE, 40, 15, ENV_PAD, 60, 1, 35, 0, 50, 12, 1, 40, 60, 0, 0, 30, 60, 35}, 1},
    {"NOCTURNE", {WAVE_TRIANGLE, 15, 10, ENV_PLUCK, 75, 1, 35, 55, 52, 19, 1, 30, 65, 0, 0, 45, 70, 45}, 3},

    /* Bank 5, retro: string machines, pulse leads, keys, flutes and bass lines */
    {"PWM STR",  {WAVE_SQUARE, 30, 0, ENV_LEAD, 55, 1, 30, 0, 50, 12, 1, 30, 45, 0, 0, 0, 0, 0}, 5},
    {"SOLINA",   {WAVE_SQUARE, 25, 0, ENV_PAD, 55, 1, 25, 0, 50, 12, 1, 25, 40, 0, 0, 0, 0, 0}, 6},
    {"80S BRS",  {WAVE_SAW, 30, 20, ENV_LEAD, 40, 1, 85, 12, 44, 12, 1, 20, 35, 10, 0, 20, 40, 30}, 0},
    {"SYNTHPOP", {WAVE_SQUARE, 35, 20, ENV_STAB, 45, 1, 60, 25, 50, 12, 0, 50, 40, 15, 0, 35, 50, 40}, 2},
    {"SYNC LD",  {WAVE_SAW, 10, 10, ENV_LEAD, 30, 1, 70, 0, 50, 12, 1, 35, 35, 25, 0, 30, 45, 35}, 3},
    {"PWM LEAD", {WAVE_SQUARE, 20, 15, ENV_LEAD, 30, 1, 55, 0, 50, 12, 1, 40, 35, 10, 0, 30, 45, 35}, 2},
    {"CLAV",     {WAVE_SQUARE, 10, 10, ENV_PLUCK, 25, 1, 85, 8, 50, 12, 0, 50, 20, 20, 0, 0, 0, 0}, 6},
    {"ORGAN",    {WAVE_SQUARE, 15, 40, ENV_ORGAN, 50, 0, 40, 0, 50, 24, 0, 50, 40, 5, 0, 0, 0, 0}, 2},
    {"E-PIANO",  {WAVE_TRIANGLE, 15, 10, ENV_PLUCK, 55, 1, 50, 40, 52, 24, 0, 50, 40, 0, 0, 20, 45, 30}, 4},
    {"VIBRAPH",  {WAVE_TRIANGLE, 5, 0, ENV_PLUCK, 70, 1, 35, 20, 50, 24, 0, 50, 55, 0, 0, 30, 55, 35}, 6},
    {"FLUTE 70", {WAVE_TRIANGLE, 10, 0, ENV_BOW, 35, 1, 30, 0, 50, 12, 1, 55, 60, 0, 0, 30, 60, 35}, 6},
    {"WHISTLE",  {WAVE_TRIANGLE, 5, 0, ENV_LEAD, 40, 1, 40, 0, 50, 12, 1, 70, 55, 0, 0, 35, 55, 40}, 8},
    {"SYNTHWAV", {WAVE_SAW, 25, 70, ENV_STAB, 40, 1, 70, 22, 50, 12, 0, 50, 20, 25, 0, 25, 60, 30}, -6},
    {"NEON BAS", {WAVE_SQUARE, 20, 60, ENV_PLUCK, 35, 1, 75, 15, 50, 12, 0, 50, 15, 20, 0, 0, 0, 0}, -4},
    {"ARPKEYS",  {WAVE_TRIANGLE, 20, 0, ENV_PLUCK, 45, 1, 40, 30, 52, 19, 0, 50, 50, 0, 0, 50, 60, 45}, 4},
    {"GALAXY",   {WAVE_SQUARE, 60, 10, ENV_LEAD, 60, 1, 45, 0, 50, 12, 1, 45, 60, 0, 0, 40, 70, 45}, 3},

    /* Bank 7 (preset numbers 97 to 112, table entries 80 to 95), supersaw: the fat sound of 90s and 2000s trance and rave.
     * Each limits its voices, see PRESET_EX: a supersaw costs three and a half times the oscillators of any other shape. */
    {"SUPERSAW", {WAVE_SUPER, 55, 0, ENV_LEAD, 50, 1, 45, 0, 50, 12, 0, 50, 30, 0, 0, 0, 0, 0}, 2},
    {"TRNC LD", {WAVE_SUPER, 45, 10, ENV_LEAD, 50, 1, 55, 0, 50, 12, 1, 25, 35, 10, 0, 40, 40, 42}, 4},
    {"HOOVER",   {WAVE_SUPER, 80, 25, ENV_LEAD, 50, 1, 45, 25, 20, 12, 0, 50, 20, 35, 0, 0, 0, 0}, 0},
    {"SUPERPAD", {WAVE_SUPER, 40, 0, ENV_PAD, 60, 1, 30, 0, 50, 19, 1, 30, 70, 0, 0, 25, 55, 40}, 3},
    {"SUPR PLK", {WAVE_SUPER, 50, 0, ENV_PLUCK, 50, 1, 75, 24, 50, 12, 0, 50, 30, 5, 0, 45, 50, 48}, 3},
    {"SUPERBAS", {WAVE_SUPER, 25, 70, ENV_PLUCK, 40, 1, 40, 18, 50, 12, 0, 50, 10, 25, 0, 0, 0, 0}, -9},
    {"SUPR STB", {WAVE_SUPER, 55, 15, ENV_STAB, 50, 1, 80, 20, 48, 12, 0, 50, 28, 10, 0, 30, 45, 40}, 1},
    {"SUPR MON", {WAVE_SUPER, 65, 20, ENV_LEAD, 50, 1, 55, 0, 50, 12, 1, 30, 30, 20, 0, 42, 45, 45}, 3},

    /* Bank 7, acid: the squelch of a TB-303 and the 90s acid rave records that were built on it. A 303 is one oscillator,
     * a resonant filter with a short decaying envelope and a slide between notes, so these are mono (one voice, with
     * GLIDE for the slide) with the filter envelope wide open and decaying fast. What makes it acid is RESONANCE, which
     * is a knob and not part of a preset: turn it up to about 70 %, and move CUTOFF to taste. */
    {"ACID 303", {WAVE_SAW, 6, 0, ENV_PLUCK, 50, 1, 80, 28, 50, 12, 0, 50, 8, 20, 0, 25, 40, 35}, -4},
    {"ACID SQR", {WAVE_SQUARE, 6, 0, ENV_PLUCK, 50, 1, 75, 24, 50, 12, 0, 50, 8, 25, 0, 25, 40, 35}, -2},
    {"RAVE ACD", {WAVE_SAW, 8, 0, ENV_PLUCK, 50, 1, 100, 18, 50, 12, 0, 50, 12, 55, 12, 45, 38, 50}, -3},
    {"ACIDBASS", {WAVE_SAW, 4, 40, ENV_PLUCK, 40, 1, 70, 34, 50, 12, 0, 50, 6, 30, 0, 0, 0, 0}, -10},
    {"SQUELCH",  {WAVE_SAW, 5, 0, ENV_PLUCK, 50, 1, 100, 14, 50, 12, 0, 50, 10, 40, 10, 20, 35, 30}, 0},
    {"ACID LD",  {WAVE_SAW, 10, 0, ENV_LEAD, 50, 1, 75, 40, 50, 24, 1, 20, 25, 35, 0, 40, 60, 55}, 3},
    {"ACID SEQ", {WAVE_SAW, 6, 0, ENV_PLUCK, 50, 1, 90, 22, 50, 12, 0, 50, 10, 25, 0, 35, 50, 45}, -2},
    {"ACID SUB", {WAVE_SQUARE, 4, 60, ENV_PLUCK, 50, 1, 60, 55, 50, 12, 0, 50, 6, 15, 0, 0, 0, 0}, -12},
};

/* Starting point of the 16 USER slots: a plain pad to build on. */
static const core_t INIT_CORE = {WAVE_SQUARE, 40, 20, ENV_PAD, 50, 1, 40, 0, 50, 12, 1, 30, 40, 0, 0, 0, 0, 0};

/* The effect fields of the factory presets, by preset number minus one; the rest are all 0. */
static const fx_t PRESET_FX[FACTORY] = {
    [0] = {.chorus = 25},                                                   /* WARM PAD */
    [3] = {.wobble = 60, .dtone = 45, .chorus = 30, .crush = 14},           /* TAPE PAD */
    [5] = {.shimmer = 30, .chorus = 30},                                    /* NEBULA */
    [6] = {.chorus = 50, .drift = 15},                                      /* STRINGS */
    [7] = {.noise = 15, .chorus = 20},                                      /* MELLOFLT */
    [9] = {.chorus = 40, .drift = 20},                                      /* VIOLINS */
    [17] = {.ring = 30},                                                    /* BELL */
    [18] = {.chorus = 60, .pwm = 25},                                       /* JUNOKEYS */
    [23] = {.chorus = 30, .drift = 40, .limit = 40},                        /* REESE */
    [24] = {.glide = 12},                                                   /* SAWLEAD */
    [25] = {.pwm = 40, .glide = 10},                                        /* SQRLEAD */
    [26] = {.glide = 15},                                                   /* SOLO 5TH */
    [27] = {.drift = 50, .wobble = 25},                                     /* DRONE */
    [28] = {.noise = 25, .phaser = 40},                                     /* RISER */
    [31] = {.shimmer = 60, .chorus = 35},                                   /* SHIMMER */
    [33] = {.wobble = 70, .dtone = 50, .chorus = 30},                       /* TAPE SEA */
    [35] = {.shimmer = 35},                                                 /* MOONLIT */
    [37] = {.chorus = 40, .noise = 8},                                      /* CHOIR 80 */
    [39] = {.dtone = 55, .wobble = 30},                                     /* FADEOUT */
    [40] = {.shimmer = 55, .chorus = 30},                                   /* MIRAGE */
    [42] = {.chorus = 45, .wobble = 20},                                    /* DREAMKEY */
    [43] = {.phaser = 35, .chorus = 35},                                    /* SLOWDIVE */
    [46] = {.drift = 60, .wobble = 40, .chorus = 30},                       /* DRIFT */
    [47] = {.shimmer = 40, .chorus = 35, .dtone = 30},                      /* AFTERGLO */
    [48] = {.chorus = 25, .limit = 40, .drift = 30},                        /* BRAAM */
    [49] = {.chorus = 30, .limit = 50, .drift = 25},                        /* TRAILER */
    [50] = {.limit = 60},                                                   /* DEEPHIT */
    [51] = {.limit = 50},                                                   /* SUBDROP */
    [52] = {.chorus = 20, .limit = 30, .ring = 30},                        /* STING */
    [53] = {.noise = 12, .phaser = 35, .drift = 50, .chorus = 20, .gate = 40}, /* TENSION */
    [54] = {.noise = 45, .chorus = 30, .shimmer = 20, .drift = 40},         /* WHISPER */
    [55] = {.shimmer = 45, .chorus = 35},                                   /* ICE PAD */
    [56] = {.limit = 50, .drift = 40, .wobble = 20},                        /* MONOLITH */
    [57] = {.shimmer = 70, .dtone = 40, .chorus = 40},                      /* FROZEN */
    [58] = {.noise = 25, .phaser = 50, .pwm = 60, .drift = 60, .wobble = 30, .ring = 20}, /* GHOSTS */
    [59] = {.shimmer = 35, .chorus = 50, .limit = 40, .flange = 20, .pwm = 50}, /* OBLIVION */
    [60] = {.noise = 8, .chorus = 45},                                      /* CHOIR AH */
    [61] = {.noise = 60, .drift = 60, .phaser = 30},                        /* WINDS */
    [62] = {.pwm = 65, .chorus = 55},                                       /* STRATOS */
    [63] = {.chorus = 30, .dtone = 35, .tremolo = 25},                      /* NOCTURNE */
    [64] = {.pwm = 70, .chorus = 60, .drift = 20},                          /* PWM STR */
    [65] = {.chorus = 75, .phaser = 30, .wobble = 15},                      /* SOLINA */
    [66] = {.chorus = 30},                                                  /* 80S BRS */
    [67] = {.chorus = 35},                                                  /* SYNTHPOP */
    [68] = {.sync = 70, .glide = 15},                                       /* SYNC LD */
    [69] = {.pwm = 60, .chorus = 40, .glide = 10},                          /* PWM LEAD */
    [70] = {.pwm = 30},                                                     /* CLAV */
    [71] = {.tremolo = 40, .phaser = 35, .chorus = 25},                     /* ORGAN */
    [72] = {.tremolo = 30, .chorus = 40},                                   /* E-PIANO */
    [73] = {.tremolo = 70, .ring = 20},                                     /* VIBRAPH */
    [74] = {.noise = 18, .glide = 10},                                      /* FLUTE 70 */
    [75] = {.noise = 5, .glide = 30},                                       /* WHISTLE */
    [76] = {.chorus = 20, .limit = 30},                                     /* SYNTHWAV */
    [77] = {.pwm = 50, .glide = 20},                                        /* NEON BAS */
    [78] = {.chorus = 30},                                                  /* ARPKEYS */
    [79] = {.pwm = 50, .chorus = 50, .phaser = 30, .shimmer = 25, .drift = 30}, /* GALAXY */
    [81] = {.glide = 12},                                                   /* TRNC LD */
    [82] = {.chorus = 20, .drift = 10},                                     /* HOOVER */
    [83] = {.chorus = 20, .shimmer = 20, .drift = 15},                      /* SUPERPAD */
    [84] = {.dtone = 20},                                                   /* SUPR PLK */
    [87] = {.glide = 24},                                                   /* SUPR MON */
    [88] = {.glide = 22},                                                   /* ACID 303 */
    [89] = {.glide = 22},                                                   /* ACID SQR */
    [90] = {.glide = 14, .crush = 8, .dtone = 25},                          /* RAVE ACD */
    [91] = {.glide = 16},                                                   /* ACIDBASS */
    [92] = {.glide = 25},                                                   /* SQUELCH */
    [93] = {.glide = 20, .dtone = 25},                                      /* ACID LD */
    [94] = {.glide = 10},                                                   /* ACID SEQ */
    [95] = {.glide = 12},                                                   /* ACID SUB */
};

/* The custom amplitude envelope and the voice limit of the presets of bank 7; all the others leave them at 0 (the shape
 * in `env`, all eight voices). Times are 0 (1 ms) to 100 (5 s) on a log scale: 8 is 2 ms, 50 is 70 ms, 70 is 390 ms. */
static const ex_t PRESET_EX[FACTORY] = {
    [80] = {.ecustom = 1, .eatk = 6, .edec = 70, .esus = 80, .erel = 50, .voices = 4},     /* SUPERSAW */
    [81] = {.ecustom = 1, .eatk = 8, .edec = 60, .esus = 75, .erel = 45, .voices = 3},     /* TRNC LD */
    [82] = {.ecustom = 1, .eatk = 14, .edec = 80, .esus = 85, .erel = 50, .voices = 3},    /* HOOVER */
    [83] = {.ecustom = 1, .eatk = 68, .edec = 80, .esus = 85, .erel = 80, .voices = 4},    /* SUPERPAD */
    [84] = {.ecustom = 1, .eatk = 0, .edec = 48, .esus = 0, .erel = 38, .voices = 4},      /* SUPR PLK */
    [85] = {.ecustom = 1, .eatk = 0, .edec = 62, .esus = 70, .erel = 30, .voices = 2},     /* SUPERBAS */
    [86] = {.ecustom = 1, .eatk = 0, .edec = 52, .esus = 20, .erel = 40, .voices = 4},     /* SUPR STB */
    [87] = {.ecustom = 1, .eatk = 4, .edec = 62, .esus = 80, .erel = 42, .voices = 1},     /* SUPR MON */
    [88] = {.ecustom = 1, .eatk = 8, .edec = 80, .esus = 88, .erel = 32, .voices = 1},     /* ACID 303 */
    [89] = {.ecustom = 1, .eatk = 8, .edec = 80, .esus = 88, .erel = 32, .voices = 1},     /* ACID SQR */
    [90] = {.ecustom = 1, .eatk = 6, .edec = 75, .esus = 85, .erel = 28, .voices = 1},     /* RAVE ACD */
    [91] = {.ecustom = 1, .eatk = 6, .edec = 85, .esus = 90, .erel = 36, .voices = 1},     /* ACIDBASS */
    [92] = {.ecustom = 1, .eatk = 5, .edec = 70, .esus = 80, .erel = 26, .voices = 1},     /* SQUELCH */
    [93] = {.ecustom = 1, .eatk = 8, .edec = 75, .esus = 85, .erel = 40, .voices = 1},     /* ACID LD */
    [94] = {.ecustom = 1, .eatk = 4, .edec = 52, .esus = 10, .erel = 26, .voices = 1},     /* ACID SEQ */
    [95] = {.ecustom = 1, .eatk = 10, .edec = 85, .esus = 92, .erel = 40, .voices = 1},    /* ACID SUB */
};

/* The family label of a preset number: the themes, bank by bank (see ORDER). */
static const char *family(int preset) {
    return preset < 6 ? "PAD" : preset < 11 ? "STR" : preset < 16 ? "BRS" : preset < 24 ? "KEY" :
        preset < 28 ? "BAS" : preset < 32 ? "LED" : preset < 48 ? "RET" : preset < 56 ? "SUP" :
        preset < 64 ? "ACD" : preset < 80 ? "DRM" : preset < 91 ? "CIN" : preset < 96 ? "FX " : "USR";
}

static const struct { const char *name; float attack, decay, sustain, release; } ENV[ENVS] = {
    {"PAD", 760.0f, 1500.0f, 0.84f, 3600.0f},
    {"LEAD", 260.0f, 1300.0f, 0.80f, 2400.0f},
    {"PLUCK", 12.0f, 720.0f, 0.18f, 850.0f},
    {"SWELL", 1400.0f, 2000.0f, 0.90f, 4200.0f},
    {"HIT", 4.0f, 1100.0f, 0.05f, 1600.0f},
    {"ORGAN", 8.0f, 120.0f, 1.00f, 220.0f},
    {"STAB", 10.0f, 380.0f, 0.30f, 450.0f},
    {"BOW", 520.0f, 900.0f, 0.92f, 1500.0f},
};

typedef struct {
    jt_osc_t osc[3];
    jt_env_t amp;
    jt_svf_t filter;
    float note, target, velocity, glide, pressure;
    float drift_p, drift_c, pw;         /* wander in pitch and cutoff, pulse width */
    float detune_mul, filter_offset, env_scale;
    float xp[5], xi[5];                 /* the five extra saws of a supersaw: phase and step */
    uint32_t age, held_samples;
    int16_t owner;
} voice_t;

static voice_t voices[VOICES];
static jt_lfo_t pitch_lfo;
static jt_lfo_t filter_lfo;
static jt_reverb_t reverb;
#define DELAY_LEN 4096          /* 16 kHz: 256 ms in 8 KiB */
static int16_t delay_line[DELAY_LEN];
static int16_t chorus_buf[1024];            /* 32 ms at 32 kHz */
static int16_t flange_buf[512];             /* 16 ms */
static uint32_t chorus_w, flange_w;         /* write positions of the two rings */
static jt_tape_t shim_tape;                 /* the echo line again, read by the shimmer grains */
static jt_grains_t grains;
static float lim_env, lim_th = 1.0f, lim_makeup = 1.0f;

/* A delay ring read with linear interpolation: the effects call it up to four times a sample,
 * so it is written out here without the core's tape range checks. The result is in 16-bit units. */
static inline float ring_read(const int16_t *buf, uint32_t w, uint32_t mask, float delay) {
    uint32_t whole = (uint32_t)delay;
    float frac = delay - (float)whole;
    uint32_t i = (w - whole) & mask;
    float a = (float)buf[i], b = (float)buf[(i - 1) & mask];
    return a + (b - a) * frac;
}

static inline int16_t ring_sample(float x) {
    x *= 30000.0f;
    return (int16_t)(x > 32767.0f ? 32767.0f : x < -32768.0f ? -32768.0f : x);
}

/* The master limiter: when the level passes the ceiling, the gain follows it down quickly and
 * comes back slowly. The output stage's soft clip catches what gets through before it reacts. */
static inline __attribute__((always_inline)) float limit_sample(float x) {
    float ax = x < 0.0f ? -x : x;
    lim_env += (ax - lim_env) * (ax > lim_env ? 0.25f : 0.0004f);
    float g = lim_env > lim_th ? lim_th / lim_env : 1.0f;
    return x * g * lim_makeup;
}

static patch_t patch;                       /* what is playing: a preset plus tweaks */
static patch_t base;                        /* the preset as stored: the factory sound or its saved tweaks */
static volatile int32_t bright_offset;
static volatile float rev_mix = 0.55f;
static volatile uint32_t audio_samples;     /* the clock: every timeout counts these */

static volatile int8_t pattern[STEPS];
static volatile uint32_t tempo = 86;
static volatile uint32_t transport;
static volatile uint32_t start_pending;
static volatile uint32_t stop_pending;
static uint32_t sample_in_step, step_index = STEPS - 1;     /* the sequencer's place; the clock code below moves it */
static uint8_t g_arp_rate = 1;                              /* the arpeggiator's rate, 0 to 3; it starts at 1/16 */

/* ---- MIDI clock in. While clock ticks (F8, 24 a beat) arrive over USB or the JT-4000M's socket,
 * the sequencer plays a step every 6 ticks, the arpeggiator is locked to those steps and the
 * tempo-locked effects follow the measured tempo. Start (FA), continue (FB), stop (FC) and song
 * position (F2) are obeyed. Half a second without a tick gives the tempo back to the panel.
 * render reads the MIDI queue, so the clock keeps its time while the main loop is busy; what is
 * not clock goes on to the main loop in a small ring. The method and its timing constants come
 * from the acid example of the upstream jt4000-sdk (Helge Sverre, MIT, commit a5d24e4). ---- */
#define CLK_TICKS 25                        /* tick times kept: 24 intervals, one beat */
#define CLK_GONE 16000                      /* 0.5 s without a tick: the clock has stopped */
#define START_WAIT 3200                     /* 0.1 s: a start with no tick by then came with no clock */
#define START_KEEP 64000                    /* 2 s: a clock that begins this long after a start is that start's */
static volatile uint8_t ext;                /* ticks are arriving: the clock sets the tempo */
static volatile uint32_t ext_step_due;      /* sixteenth steps whose tick has come and render has not played */
static volatile uint32_t ext_bpm = 86;      /* the tempo measured from the ticks */
static volatile float ext_step_samples = 5581.0f;
static uint32_t clk_ticks;                  /* ticks since the start: the arpeggiator's notes fall on them */
static volatile uint32_t ext_arp_due;       /* arpeggiator notes whose tick has come and render has not played */
static const uint8_t ARP_TICKS[4] = {12, 6, 3, 4};      /* 1/8, 1/16, 1/32, 1/16 triplet in ticks */
static struct {
    uint32_t at[CLK_TICKS], last, start_at;
    int n, w, count;
    uint8_t start;                          /* FA or FB that came with no clock, and no stop since; 0 = none */
    uint8_t start_new;                      /* ... and render has not acted on it yet */
} clk;

static uint32_t mq[64];                     /* events render hands to the main loop */
static volatile uint8_t mq_w, mq_r;

static bool midi_pop(uint8_t ev[4]) {
    if (mq_r == mq_w) return false;
    uint32_t e = mq[mq_r];
    mq_r = (uint8_t)((mq_r + 1) % 64);
    ev[0] = (uint8_t)e;
    ev[1] = (uint8_t)(e >> 8);
    ev[2] = (uint8_t)(e >> 16);
    ev[3] = (uint8_t)(e >> 24);
    return true;
}

static void clk_rewind(void) {              /* the next step that plays is step 1 */
    step_index = STEPS - 1;
    clk.count = 0;
    clk_ticks = 0;
    ext_step_due = ext_arp_due = 0;
}

/* The clock has arrived. The sequencer stops and waits for a start, unless the start came just before. */
static void clk_follow(uint32_t now) {
    ext = 1;
    clk.n = clk.count = 0;
    clk_ticks = 0;
    ext_step_due = ext_arp_due = 0;
    if (clk.start && now - clk.start_at < START_KEEP) {
        if (clk.start == 0xFA) clk_rewind();
        stop_pending = 1;
        transport = 1;
    } else if (transport) {
        transport = 0;
        stop_pending = 1;
    }
    clk.start = 0;
    clk.start_new = 0;
}

/* One tick, 24 a beat: a sixteenth step every 6. The step length is measured over the last
 * beat of ticks; once a whole beat is in, the measure is smoothed too, because a tick's time is
 * that of the 2 ms block that read it. */
static void clk_tick(uint32_t now) {
    clk.last = now;
    clk.at[clk.w] = now;
    clk.w = (clk.w + 1) % CLK_TICKS;
    if (clk.n < CLK_TICKS) clk.n++;
    if (clk.n >= 2) {
        float st = (float)(now - clk.at[(clk.w + CLK_TICKS - clk.n) % CLK_TICKS]) * 6.0f / (float)(clk.n - 1);
        st = st < 1600.0f ? 1600.0f : st > 16000.0f ? 16000.0f : st;                    /* 300 to 30 BPM */
        float sm = clk.n < CLK_TICKS ? st : ext_step_samples + (st - ext_step_samples) * 0.1f;
        ext_step_samples = sm;
        ext_bpm = (uint32_t)((float)(JT_SAMPLE_RATE * 15u) / sm + 0.5f);
    }
    if (clk.count == 0) ext_step_due++;
    if (clk_ticks % ARP_TICKS[g_arp_rate & 3] == 0) ext_arp_due++;
    clk_ticks++;
    clk.count = (clk.count + 1) % 6;
}

/* One event out of the MIDI queue: clock bytes act here, everything else waits for the main loop. */
static void clk_event(const uint8_t ev[4], uint32_t now) {
    int kind = ev[0] & 0x0F;
    uint8_t st = ev[1];
    if (kind == 0xF) {
        if (st == 0xF8) {
            if (!ext) clk_follow(now);
            clk_tick(now);
        } else if (st == 0xFA || st == 0xFB) {      /* start: the first step, at the next tick. continue: from where it stopped */
            if (!ext) {                             /* no clock yet: render waits START_WAIT for one */
                clk.start = st;
                clk.start_at = now;
                clk.start_new = 1;
            } else {
                clk.last = now;
                if (st == 0xFA) clk_rewind();
                stop_pending = 1;                   /* a note still sounding from before ends */
                transport = 1;
            }
        } else if (st == 0xFC) {
            clk.start = 0;
            clk.start_new = 0;
            if (transport) {
                transport = 0;
                stop_pending = 1;
            }
        }
        if (st >= 0xF8) return;                     /* other real-time bytes (active sensing) are not for the main loop */
    }
    if (st == 0xF2 && (kind == 2 || kind == 3 || kind == 0xF)) {    /* song position in sixteenths: the next tick plays it */
        if (ext) {
            uint32_t pos = (uint32_t)(ev[2] | ev[3] << 7);
            step_index = (pos + STEPS - 1) & (STEPS - 1);
            clk.count = 0;
            clk_ticks = pos * 6;
            ext_step_due = ext_arp_due = 0;
        }
        return;
    }
    uint8_t next = (uint8_t)((mq_w + 1) % 64);
    if (next != mq_r) {
        mq[mq_w] = (uint32_t)ev[0] | (uint32_t)ev[1] << 8 | (uint32_t)ev[2] << 16 | (uint32_t)ev[3] << 24;
        mq_w = next;
    }
}
static volatile int32_t sequence_midi_note = -1;
static volatile uint32_t playing_step;
static volatile float filter_envelope;
static volatile uint32_t cutoff_control = 650;
static volatile uint32_t resonance_control = 260;
static volatile uint32_t mod_wheel;
static volatile uint32_t channel_pressure;
static uint32_t voice_age;
/* Playing settings that belong to you and not to a preset. They live in the setup record. */
static uint8_t g_scale, g_root, g_chord, g_arp, g_arp_oct;
static volatile uint16_t arp_mask;      /* the touch keys the arpeggiator plays: held, or latched */
static uint32_t midi_down[4], midi_latched[4];      /* notes held on USB MIDI (any channel), and the ones latch keeps; one bit a note */
static volatile uint32_t midi_arp[4];   /* what the arpeggiator plays from USB MIDI: both of the above */
static volatile uint8_t arp_any;        /* the arpeggiator has something to play */
static uint8_t arp_last = 1;            /* the mode the ARP button switches on: the last one chosen, UP at first */
static int key_note[JT_KEYBOARD_KEYS];  /* the note each key started; for a chord, its lowest */
static float last_note = -1.0f;         /* the note GLIDE slides from */
static uint32_t voice_cursor;

/* MIDI the audio interrupt wants sent: the main loop sends it. */
static volatile uint8_t midi_q[16][3];
static volatile uint8_t midi_head, midi_tail;

static void queue_midi(uint8_t status, uint8_t d1, uint8_t d2) {
    uint8_t next = (uint8_t)((midi_head + 1) & 15);
    if (next == midi_tail) return;
    midi_q[midi_head][0] = status;
    midi_q[midi_head][1] = d1;
    midi_q[midi_head][2] = d2;
    midi_head = next;
}

/* An envelope time from its 0 to 100 knob: 1 ms to 5 s, 12.29 octaves (log2 of 5000) over the range. The editor
 * uses the same curve to show the values and to turn a shape into the four knobs. */
static float env_ms(int v) { return jt_exp2((float)v * 0.122877f); }

static void set_envelopes(void) {
    float time = jt_exp2(((float)patch.time - 50.0f) * 0.04f);      /* 0.25 to 4 times */
    float attack = ENV[patch.env].attack, decay = ENV[patch.env].decay, sustain = ENV[patch.env].sustain, release = ENV[patch.env].release;
    if (patch.ecustom) {
        attack = env_ms(patch.eatk);
        decay = env_ms(patch.edec);
        sustain = (float)patch.esus * 0.01f;
        release = env_ms(patch.erel);
    }
    for (int i = 0; i < VOICES; i++) {
        float scale = voices[i].env_scale;
        jt_env_set(&voices[i].amp, SR, attack * time * (1.0f + scale), decay * (1.0f + 0.5f * scale), sustain,
                   release * time * (1.0f + 1.6f * scale));
    }
}

static void set_waves(void) {
    int wave = patch.wave == WAVE_SQUARE ? JT_WAVE_SQUARE : patch.wave == WAVE_TRIANGLE ? JT_WAVE_TRIANGLE : JT_WAVE_SAW;
    for (int i = 0; i < VOICES; i++) {
        voices[i].osc[0].wave = (uint8_t)wave;
        voices[i].osc[1].wave = (uint8_t)wave;
    }
}

static void set_motion(void) {
    float rate = jt_exp2(((float)patch.motion - 50.0f) * 0.02f);    /* half to double speed */
    jt_lfo_hz(&pitch_lfo, 0.11f * rate, SR / JT_AUDIO_BLOCK);
    jt_lfo_hz(&filter_lfo, 0.06f * rate, SR / JT_AUDIO_BLOCK);
}

static void set_reverb(void) {
    reverb.decay = 0.80f + (float)patch.rev * 0.0015f;
    reverb.damp = 0.68f;
    rev_mix = (float)patch.rev * 0.011f;
}

/* Call with the audio interrupt off. */
static void patch_changed(void) {
    set_waves();
    set_envelopes();
    set_motion();
    set_reverb();
}

/* The voices a new note may take: all eight, or the number the patch limits it to. A voice outside the limit
 * that is still ringing out is left alone. */
static int voice_limit(void) { return patch.voices ? (int)patch.voices : VOICES; }

/* Mono: the notes held, the newest last, so that letting go of one goes back to the one before. */
static struct { int16_t owner; uint8_t note, velocity; } held[VOICES];
static int held_n;

static void held_remove(int owner) {
    for (int i = 0; i < held_n; i++) {
        if (held[i].owner == owner) {
            for (int j = i; j + 1 < held_n; j++) held[j] = held[j + 1];
            held_n--;
            return;
        }
    }
}

static void held_push(int owner, int note, int velocity) {
    held_remove(owner);
    if (held_n == VOICES) {
        for (int j = 0; j + 1 < held_n; j++) held[j] = held[j + 1];
        held_n--;
    }
    held[held_n].owner = (int16_t)owner;
    held[held_n].note = (uint8_t)note;
    held[held_n].velocity = (uint8_t)velocity;
    held_n++;
}

static int allocate_voice(int owner) {
    const int limit = voice_limit();
    for (int i = 0; i < VOICES; i++)
        if (voices[i].owner == owner) return i;
    for (int offset = 0; offset < limit; offset++) {
        int i = (int)((voice_cursor + (uint32_t)offset) % (uint32_t)limit);
        if (voices[i].amp.stage == 0) return i;
    }
    int best = -1;
    float quietest = 1e9f;
    for (int i = 0; i < limit; i++) {
        if (voices[i].owner < 0 && voices[i].amp.level < quietest) {
            quietest = voices[i].amp.level;
            best = i;
        }
    }
    if (best >= 0) return best;
    uint32_t oldest = UINT32_MAX;
    for (int i = 0; i < limit; i++) {
        if (voices[i].age < oldest) {
            oldest = voices[i].age;
            best = i;
        }
    }
    return best;
}

static void note_on(int note, int velocity, int owner) {
    if (note < 0) note = 0;
    if (note > 127) note = 127;
    const int mono = patch.voices == 1;
    int best = allocate_voice(owner);
    voice_t *v = &voices[best];
    int glide = v->owner >= 0 && v->amp.stage != 0;
    if (mono) held_push(owner, note, velocity);
    v->target = (float)note;
    if (patch.glide && last_note >= 0.0f) {
        /* portamento: 15 ms at 1 to 1.5 s at 100; the voice moves once per 2 ms block */
        float coef = 2.0f / (15.0f * jt_exp2((float)patch.glide * 0.0664f));
        v->note = last_note;
        v->glide = coef > 1.0f ? 1.0f : coef;
    } else if (glide) v->glide = 0.12f;
    else {
        v->note = v->target;
        v->glide = 1.0f;
    }
    v->velocity = (float)velocity * (1.0f / 127.0f);
    v->pressure = 0.0f;
    v->owner = (int16_t)owner;
    v->age = ++voice_age;
    v->held_samples = 0;
    voice_cursor = ((uint32_t)best + 1u) % (uint32_t)voice_limit();
    last_note = (float)note;
    if (mono && glide) return;              /* mono, a key is already down: slide to the new note, no new attack */
    v->filter.s1 = 0.0f;
    v->filter.s2 = 0.0f;
    jt_env_gate(&v->amp, true);
}

static void note_off(int owner) {
    const int was_newest = held_n > 0 && held[held_n - 1].owner == owner;
    held_remove(owner);
    if (patch.voices == 1 && was_newest && held_n > 0 && voices[0].owner == owner) {
        /* mono: back to the note that is still held, sliding, with no new attack */
        voice_t *v = &voices[0];
        v->owner = held[held_n - 1].owner;
        v->target = (float)held[held_n - 1].note;
        v->glide = 0.12f;
        if (patch.glide) {
            float coef = 2.0f / (15.0f * jt_exp2((float)patch.glide * 0.0664f));
            v->glide = coef > 1.0f ? 1.0f : coef;
        }
        last_note = v->target;
        return;
    }
    for (int i = 0; i < VOICES; i++) {
        voice_t *v = &voices[i];
        if (v->owner == owner) {
            v->owner = -1;
            v->pressure = 0.0f;
            jt_env_gate(&v->amp, false);
        }
    }
}

static void sequence_note_off(void) {
    note_off(SEQ_OWNER);
    if (sequence_midi_note >= 0) queue_midi(0x80, (uint8_t)sequence_midi_note, 0);
    sequence_midi_note = -1;
}

static int step_active(int step) {
    return pattern[step] >= -12 && pattern[step] <= 24;
}

static void start_step(int step) {
    sequence_note_off();
    if (!step_active(step)) return;
    int note = 60 + pattern[step];
    note_on(note, 108, SEQ_OWNER);
    queue_midi(0x90, (uint8_t)note, 108);
    sequence_midi_note = note;
}

/* The arpeggiator runs in the audio interrupt on the sequencer's clock (a 16th note is one
 * sequencer step). It plays the notes held (or latched) on the touch keys and on USB MIDI, lowest first, over one to
 * three octaves. */
#define GATE_PATTERN 0xAD6Du    /* sixteen steps, lowest bit first: x.xx.xx.x.xx.x.x */
static const uint8_t ARP_NUM[4] = {2, 1, 1, 2}, ARP_DEN[4] = {1, 1, 2, 3};     /* 1/8, 1/16, 1/32, 1/16 triplet */
static uint32_t arp_count, arp_open;
static int arp_index, arp_dir = 1, arp_midi_note = -1, arp_fresh = 1;

static void arp_release(void) {
    if (!arp_open) return;
    note_off(ARP_OWNER);
    queue_midi(0x80, (uint8_t)arp_midi_note, 0);
    arp_open = 0;
}

static void arp_start(void) {
    uint32_t have[4] = {midi_arp[0], midi_arp[1], midi_arp[2], midi_arp[3]};      /* one bit a note, from the keys and USB */
    for (int k = 0; k < JT_KEYBOARD_KEYS; k++) {
        if (!(arp_mask & JT_KEYBOARD_BIT(k))) continue;
        int n = key_note[k] & 127;
        have[n >> 5] |= 1u << (n & 31);
    }
    int notes[48], count = 0;
    for (int o = 0; o <= g_arp_oct; o++) {
        for (int n = 0; n < 128 && count < 48; n++) {
            if (!(have[n >> 5] & (1u << (n & 31)))) continue;
            int note = n + 12 * o;
            notes[count++] = note > 127 ? 127 : note;
        }
    }
    if (!count) return;
    if (arp_fresh) {                        /* a new gesture starts at the bottom, or the top for DOWN */
        arp_index = g_arp == 2 ? count : -1;
        arp_dir = 1;
        arp_fresh = 0;
    }
    if (g_arp == 1) {
        arp_index = (arp_index + 1) % count;
    } else if (g_arp == 2) {
        arp_index = (arp_index + count - 1) % count;
    } else if (g_arp == 3) {
        if (count < 2) {
            arp_index = 0;
        } else {
            arp_index += arp_dir;
            if (arp_index >= count) {
                arp_dir = -1;
                arp_index = count - 2;
            } else if (arp_index < 0) {
                arp_dir = 1;
                arp_index = 1;
            }
        }
    } else {
        arp_index = (int)((jt_rand() * 0.5f + 0.5f) * (float)count) % count;
    }
    if (arp_index < 0) arp_index = 0;
    int note = notes[arp_index % count];
    note_on(note, 100, ARP_OWNER);
    queue_midi(0x90, (uint8_t)note, 100);
    arp_midi_note = note;
    arp_open = 1;
}

/* A pulse wave whose width can move: the core's square is always half and half. The same
 * polyBLEP rounding of the two steps as the core uses, and the average taken out again. */
static inline __attribute__((always_inline)) float blep_edge(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

/* ---- the voices, a block at a time ----
 * The voice loop is the expensive part of this synth: eight voices, each with three oscillators,
 * a filter and an envelope, 32,000 times a second. It used to run sample by sample through the
 * the core's functions, so every phase and filter state was loaded from memory and stored back for
 * every sample. Now a voice runs a whole block with its state in registers and the maths written
 * out inline, with one copy of the loop for each waveform. The sound is the same. */
/* Code that runs from RAM. The flash is on 8 wait states at 170 MHz and its cache holds 256
 * bytes, so code that does not fit it runs at about a third of the speed; measured on the synth,
 * the audio interrupt took twice what the simulator said. RAM has no wait states. The linker
 * keeps `.data*` sections in RAM and the start-up code copies them from flash. */
#ifdef JT_HOST
#define RAMFN __attribute__((noinline))
#else
#define RAMFN __attribute__((section(".data.ramfunc"), noinline, aligned(4)))
#endif

typedef struct {
    float sub_gain, noise_gain, sync_amt;
    float drive_in, drive_bias, drive_dc, drive_out, destroy_in, destroy_out;
    float release_boost;                /* 1, or more while the CPU is short of time */
    uint8_t wave, pulse, super, drive_on, destroy_on;
} vmix_t;

static inline __attribute__((always_inline)) float sclip(float x) {
    if (x > 1.0f) x = 1.0f;
    if (x < -1.0f) x = -1.0f;
    return x * (1.5f - 0.5f * x * x);
}

static inline __attribute__((always_inline)) float pulse_at(float p, float dt, float w) {
    float p2 = p - w;
    if (p2 < 0.0f) p2 += 1.0f;
    return (p < w ? 1.0f : -1.0f) + blep_edge(p, dt) - blep_edge(p2, dt) - (2.0f * w - 1.0f);
}

/* One cycle from a table of 256 steps and a repeated 257th, read with linear interpolation. */
static inline __attribute__((always_inline)) float table_at(const int16_t *t, float p) {
    float x = p * 256.0f;
    int i = (int)x;
    float a = (float)t[i];
    return (a + ((float)t[i + 1] - a) * (x - (float)i)) * (1.0f / 32767.0f);
}

/* The shapes after the first three. Each is about as loud as a saw and has no DC offset. The ones that are a
 * sum of sines or a fold come from tables (tools/gen_waves.py), which cost a lot less than working them
 * out: with eight voices the formulas took the load from 63% to 90%. The pulse is band-limited, the smooth ones
 * are not and the filter takes care of the rest. They are a call away from the voice loop on purpose: inlined
 * they made mix_voice, which lives in RAM, 2.5 KB bigger and took half of what the stack has. */
static __attribute__((noinline)) float other_wave(int w, float p, float dt) {      /* in flash */
    switch (w) {
    case WAVE_SINE:
        return table_at(WT_SINE, p);
    case WAVE_PULSE:
        return pulse_at(p, dt, 0.25f) * 0.7f;
    case WAVE_TRAP: {
        float t = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
        t *= 1.5f;
        return t > 1.0f ? 1.0f : t < -1.0f ? -1.0f : t;
    }
    case WAVE_ORGAN:        /* 8', 4' and 2 2/3': the first three harmonics */
        return table_at(WT_ORGAN, p);
    case WAVE_FOLD:         /* a sine pushed into a folder, 2.8 times over */
        return table_at(WT_FOLD, p);
    case WAVE_RECT:         /* |sine|: twice the pitch, hollow */
        return table_at(WT_RECT, p);
    default:                /* a cosine read at a bent phase: it falls fast and rises slowly, the break at 0.2 of the cycle */
        return table_at(WT_PD, p);
    }
}

static inline __attribute__((always_inline)) float wave_at(int w, float p, float dt) {
    if (w == WAVE_SAW) return 2.0f * p - 1.0f - blep_edge(p, dt);
    if (w == WAVE_SQUARE) {
        float p2 = p + 0.5f;
        if (p2 >= 1.0f) p2 -= 1.0f;
        return (p < 0.5f ? 1.0f : -1.0f) + blep_edge(p, dt) - blep_edge(p2, dt);
    }
    if (w == WAVE_TRIANGLE) return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
    return other_wave(w, p, dt);
}

static inline __attribute__((always_inline)) void voice_block(
        voice_t *v, float *restrict mix, int n, const vmix_t *P, float *peak, const int W, const int PULSE, const int SUPER) {
    uint32_t stage = v->amp.stage;
    float lvl = v->amp.level;
    const float ea = v->amp.a, ed = v->amp.d, es = v->amp.s;
    float er = v->amp.r;
    if (P->release_boost > 1.0f) {
        er *= P->release_boost;
        if (er > 0.5f) er = 0.5f;
    }
    float p0 = v->osc[0].phase, p1 = v->osc[1].phase, p2 = v->osc[2].phase;
    float xp[5], xi[5];
    if (SUPER) for (int k = 0; k < 5; k++) { xp[k] = v->xp[k]; xi[k] = v->xi[k]; }
    const float d0 = v->osc[0].inc, d1 = v->osc[1].inc, d2 = v->osc[2].inc;
    float s1 = v->filter.s1, s2 = v->filter.s2;
    const float a1 = v->filter.a1, a2 = v->filter.a2, a3 = v->filter.a3;
    const float gain = 0.16f + 0.84f * v->velocity * v->velocity;
    const float pw = v->pw;
    const float sub_gain = P->sub_gain, noise_gain = P->noise_gain, sync_amt = P->sync_amt;
    const int drive_on = P->drive_on, destroy_on = P->destroy_on;
    float pk = *peak;

    for (int i = 0; i < n; i++) {
        /* the amplitude envelope, as jt_env_next does it */
        if (stage == 1) {
            lvl += (1.2f - lvl) * ea;               /* aim past the top so the attack ends */
            if (lvl >= 1.0f) { lvl = 1.0f; stage = 2; }
        } else if (stage == 2) {
            lvl += (es - lvl) * ed;
        } else {
            lvl -= lvl * er;
            if (lvl < 0.0003f) { lvl = 0.0f; stage = 0; }
        }
        if (lvl > pk) pk = lvl;
        /* A release this quiet (under -56 dB) is inaudible: free the voice now instead of at
         * -70 dB, which with a long release is seconds later and keeps eight voices busy. */
        if (stage == 3 && lvl < 0.0015f) { lvl = 0.0f; stage = 0; }
        if (stage == 0) break;

        float a, b;
        const float before = p0;
        if (PULSE) a = pulse_at(p0, d0, pw); else a = wave_at(W, p0, d0);
        p0 += d0;
        if (p0 >= 1.0f) p0 -= 1.0f;
        if (sync_amt > 0.0f && p0 < before) {
            /* A wrapped: restart B where it would be that far into its own cycle */
            float ph = p0 * (d1 / d0);
            p1 = ph - (float)(int)ph;
        }
        if (PULSE) b = pulse_at(p1, d1, 1.0f - pw); else b = wave_at(W, p1, d1);
        p1 += d1;
        if (p1 >= 1.0f) p1 -= 1.0f;
        float x;
        if (SUPER) {            /* seven saws: A and B, and five more around the note */
            float e = 0.0f;
            for (int k = 0; k < 5; k++) {
                e += 2.0f * xp[k] - 1.0f - blep_edge(xp[k], xi[k]);
                xp[k] += xi[k];
                if (xp[k] >= 1.0f) xp[k] -= 1.0f;
            }
            x = (a + b + e) * 0.46f;
        } else {
            x = (a + b) * 0.62f;
        }
        if (sub_gain > 0.0f) {
            x += (p2 < 0.5f ? 4.0f * p2 - 1.0f : 3.0f - 4.0f * p2) * sub_gain;
            p2 += d2;
            if (p2 >= 1.0f) p2 -= 1.0f;
        }
        if (noise_gain > 0.0f) x += jt_rand() * noise_gain;

        /* the voice filter: the state variable filter of jt_svf_next, low-pass output */
        const float v3 = sclip(x) - s2;
        const float v1 = a1 * s1 + a2 * v3;
        const float v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        float f = v2;

        /* Drive and destroy come after the voice filter. Before it, the cutoff took the new
         * harmonics away again and the effect was barely audible. The knob's analog filter
         * still follows, so the cutoff knob tames the buzz. */
        if (drive_on | destroy_on) {
            float y = f * 2.0f;
            if (drive_on) y = (sclip(y * P->drive_in + P->drive_bias) - P->drive_dc) * P->drive_out;
            if (destroy_on) {
                /* A wavefolder: a triangle of period 4 that folds the signal back each
                 * time it passes +-1, so a lot of gain makes many folds and harmonics
                 * that are not harmonic. A hard clip on top makes it squarer. */
                float t = y * P->destroy_in * 0.25f + 64.25f;
                float fr = t - (float)(int)t;
                y = (1.0f - __builtin_fabsf(fr * 4.0f - 2.0f)) * 1.6f;
                if (y > 1.0f) y = 1.0f;
                else if (y < -1.0f) y = -1.0f;
                y *= P->destroy_out;
            }
            f = y * 0.8f;
        }
        mix[i] += f * lvl * gain;
    }

    v->amp.level = lvl;
    v->amp.stage = (uint8_t)stage;
    v->osc[0].phase = p0;
    v->osc[1].phase = p1;
    v->osc[2].phase = p2;
    if (SUPER) for (int k = 0; k < 5; k++) v->xp[k] = xp[k];
    v->filter.s1 = s1;
    v->filter.s2 = s2;
    *peak = pk;
}

static RAMFN void mix_voice(voice_t *v, float *restrict mix, int n, const vmix_t *P, float *peak) {
    voice_block(v, mix, n, P, peak, P->wave, P->pulse, P->super);
}

/* The core's reverb (jt_reverb_next in dsp.c), the same arithmetic, so that it can run from RAM. */
static int16_t rv_ap1[89], rv_ap2[131], rv_l0[443], rv_l1[577], rv_l2[691], rv_l3[809];
static int16_t *rv_line[4] = {rv_l0, rv_l1, rv_l2, rv_l3};     /* not const: these stay in RAM */
static uint16_t rv_len[4] = {443, 577, 691, 809};

static inline __attribute__((always_inline)) int16_t to16(float x) {
    x *= 32767.0f;
    if (x > 32767.0f) x = 32767.0f;
    if (x < -32767.0f) x = -32767.0f;
    return (int16_t)x;
}

static inline __attribute__((always_inline)) float fsin(float phase) {      /* jt_sin */
    float x = 2.0f * phase - 1.0f;
    float ax = x < 0 ? -x : x;
    float y = 4.0f * x * (1.0f - ax);
    float ay = y < 0 ? -y : y;
    y = 0.225f * (y * ay - y) + y;
    return -y;
}

static inline __attribute__((always_inline)) float rv_allpass(int16_t *buf, uint16_t *w, int len, float x) {
    float z = buf[*w] * (1.0f / 32767.0f);
    float v = x + 0.6f * z;
    buf[*w] = to16(v);
    if (++*w >= len) *w = 0;
    return z - 0.6f * v;
}

static RAMFN float reverb_fast(jt_reverb_t *r, float x) {
    float o[4], sum = 0.0f;
    x = rv_allpass(rv_ap1, &r->w[4], 89, x * 0.3f);
    x = rv_allpass(rv_ap2, &r->w[5], 131, x);

    r->lfo += 0.00004f;
    if (r->lfo >= 1.0f) r->lfo -= 1.0f;
    float wob = 4.0f + 3.5f * fsin(r->lfo);

    for (int i = 0; i < 4; i++) {
        int len = rv_len[i], w = r->w[i];
        if (i & 1) {
            o[i] = rv_line[i][w] * (1.0f / 32767.0f);
        } else {
            float d = i ? wob : 8.0f - wob;
            int whole = (int)d;
            float frac = d - (float)whole;
            int a = w + whole, b;
            if (a >= len) a -= len;
            b = a + 1;
            if (b >= len) b -= len;
            o[i] = (rv_line[i][a] + (rv_line[i][b] - rv_line[i][a]) * frac) * (1.0f / 32767.0f);
        }
        sum += o[i];
    }
    sum *= 0.5f;
    float g = 0.6f + 0.385f * r->decay, keep = 1.0f - 0.85f * r->damp;
    for (int i = 0; i < 4; i++) {
        r->lp[i] += (o[i] - sum - r->lp[i]) * keep;
        rv_line[i][r->w[i]] = to16(x + r->lp[i] * g);
        if (++r->w[i] >= rv_len[i]) r->w[i] = 0;
    }
    return (o[0] - o[1] + o[2] - o[3]) * 0.5f;
}

/* How long a block takes, in CPU cycles: the Cortex-M4's cycle counter (DWT). The simulator and
 * the host build have none and read zero. A block must finish in 5312 * 64 cycles. */
static volatile uint32_t load_last, load_peak;
#if EXPANDED_DIAG
#ifndef JT_HOST
extern char _ebss;
static uint32_t stack_free(void) {
    const uint32_t *q = (const uint32_t *)&_ebss;
    while ((uintptr_t)q < 0x20008000u && *q == 0xDEADBEEFu) q++;
    return (uint32_t)((uintptr_t)q - (uintptr_t)&_ebss);
}
#else
static uint32_t stack_free(void) { return 0; }
#endif
#endif
static volatile uint32_t sec_max[4];      /* worst time in events, control, voices, effects: cycles */
/* With EXPANDED_DIAG on, the synth reports how busy it is over USB MIDI every half second, as a
 * SysEx: F0 7D 01, the worst block and the last block in hundreds of cycles (two 7-bit bytes
 * each), the number of sounding voices, whether the load shedding is on, the preset, and the
 * flash controller's ACR register (five 7-bit bytes), then F7. */
#define EXPANDED_DIAG 0
static uint8_t shed;
#ifdef JT_HOST
static inline uint32_t cycle_count(void) { return 0; }
#else
static inline uint32_t cycle_count(void) { return *(volatile uint32_t *)0xE0001004u; }
#endif

/* ---- the effects and the output, a sample at a time ---- */
static uint32_t reverb_phase;
static float reverb_now, reverb_prev, half_sample, half_dry;
static uint32_t delay_pos;
static float delay_out, delay_lp, dly_mod;
static float pwm_phase;
static float chorus_phase, flange_phase, phaser_phase, trem_phase, wow_phase, flutter_phase;
static float chorus_d[3], flange_d, trem_g = 1.0f, gate_g = 1.0f, gate_pos, ring_phase;
static float ap_x[4], ap_y[4], ph_last;
static float crush_held;
static uint32_t crush_count;
static float dist_dc, dist_l1, dist_l2;      /* the distortion's DC blocker and its two low-pass poles */

typedef struct {
    float dist_gain, dist_bias, dist_comp, dist_lp;
    int dist_on;
    float crush_amt, crush_levels, ring_amt, ring_inc, phaser_amt, ph_a, flange_amt, flange_step, chorus_amt, trem_depth, trem_step, gate_depth, gate_target, delay_mix, delay_feed, mix_rev, tone_coef, dly_mod_target, shimmer_amt;
    float chorus_step[3];
    uint32_t crush_hold, delay_samples;
    int limit_on;
} fxp_t;
static fxp_t FX;

static RAMFN void effects_block(int16_t *out, const float *mixbuf, int n) {
    const int dist_on = FX.dist_on;
    const float dist_gain = FX.dist_gain, dist_bias = FX.dist_bias, dist_comp = FX.dist_comp, dist_lp = FX.dist_lp;
    const float crush_amt = FX.crush_amt;
    const float crush_levels = FX.crush_levels;
    const float ring_amt = FX.ring_amt;
    const float ring_inc = FX.ring_inc;
    const float phaser_amt = FX.phaser_amt;
    const float ph_a = FX.ph_a;
    const float flange_amt = FX.flange_amt;
    const float flange_step = FX.flange_step;
    const float chorus_amt = FX.chorus_amt;
    const float trem_depth = FX.trem_depth;
    const float trem_step = FX.trem_step;
    const float gate_depth = FX.gate_depth;
    const float gate_target = FX.gate_target;
    const float delay_mix = FX.delay_mix;
    const float delay_feed = FX.delay_feed;
    const float mix_rev = FX.mix_rev;
    const float tone_coef = FX.tone_coef;
    const float dly_mod_target = FX.dly_mod_target;
    const float shimmer_amt = FX.shimmer_amt;
    const uint32_t crush_hold = FX.crush_hold;
    const uint32_t delay_samples = FX.delay_samples;
    const int limit_on = FX.limit_on;
    const float chorus_step[3] = {FX.chorus_step[0], FX.chorus_step[1], FX.chorus_step[2]};

    for (int i = 0; i < n; i++) {
        float mix = mixbuf[i];

        float dry = mix * 0.24f;
        if (dist_on) {
            /* Two clipping stages, the first lopsided by a small bias (even harmonics, the valve), the
             * second pushing what is left toward a square; the DC the bias makes is blocked, and the
             * two-pole low-pass is the speaker, which also hides most of the aliasing. */
            float y = sclip(sclip(dry * dist_gain + dist_bias) * 1.7f);
            dist_dc += (y - dist_dc) * 0.002f;
            dist_l1 += (y - dist_dc - dist_l1) * dist_lp;
            dist_l2 += (dist_l1 - dist_l2) * dist_lp;
            dry = dist_l2 * dist_comp;
        }
        if (patch.crush) {
            if (++crush_count >= crush_hold) {
                crush_count = 0;
                float q = dry * crush_levels;
                crush_held = (float)(int)(q + (q >= 0.0f ? 0.5f : -0.5f)) / crush_levels;
            }
            dry = dry + (crush_held - dry) * (0.4f + 0.6f * crush_amt);
        }
        if (ring_amt > 0.0f) {
            ring_phase += ring_inc;
            if (ring_phase >= 1.0f) ring_phase -= 1.0f;
            dry = dry * (1.0f - 0.6f * ring_amt) + dry * fsin(ring_phase) * (0.9f * ring_amt);
        }
        if (phaser_amt > 0.0f) {
            float v = dry + ph_last * (0.55f * phaser_amt);
            for (int k = 0; k < 4; k++) {
                float y = ph_a * v + ap_x[k] - ph_a * ap_y[k];
                ap_x[k] = v;
                ap_y[k] = y;
                v = y;
            }
            ph_last = v;
            dry = dry * (1.0f - 0.5f * phaser_amt) + v * (0.5f * phaser_amt);
        }
        if (flange_amt > 0.0f) {
            flange_d += flange_step;
            float d = ring_read(flange_buf, flange_w, 511, flange_d) * (1.0f / 30000.0f);
            flange_buf[flange_w] = ring_sample(dry + d * (0.55f * flange_amt));
            flange_w = (flange_w + 1) & 511;
            dry += d * (0.7f * flange_amt);
        }
        if (chorus_amt > 0.0f) {
            chorus_buf[chorus_w] = ring_sample(dry);
            chorus_w = (chorus_w + 1) & 1023;
            chorus_d[0] += chorus_step[0];
            chorus_d[1] += chorus_step[1];
            chorus_d[2] += chorus_step[2];
            float taps = ring_read(chorus_buf, chorus_w, 1023, chorus_d[0]) +
                         ring_read(chorus_buf, chorus_w, 1023, chorus_d[1]) +
                         ring_read(chorus_buf, chorus_w, 1023, chorus_d[2]);
            dry = dry * (1.0f - 0.35f * chorus_amt) + taps * (0.25f * chorus_amt / 30000.0f);
        }
        if (trem_depth > 0.0f) {
            trem_g += trem_step;
            dry *= trem_g;
        }

        if (gate_depth > 0.0f) {
            gate_g += (gate_target - gate_g) * 0.01f;
            dry *= gate_g;
        }

        float wet = dry + delay_out * delay_mix;
        if (reverb_phase == 0) {
            half_sample = wet;
            half_dry = dry;
            float x = wet + reverb_prev * mix_rev;
            out[i] = (int16_t)(sclip(limit_on ? limit_sample(x) : x) * 30000.0f);
            reverb_phase = 1;
        } else {
            /* Echo and reverb both run at 16 kHz. The echo is fed back through the clipper
             * so that it saturates instead of running away, and the reverb hears it too.
             * Tape wobble moves the read point a fraction of a sample at a time; DLY DARK is a
             * low-pass in the feedback; the shimmer is octave-up grains of the echo line. */
            float input = 0.5f * (half_sample + wet);
            dly_mod += (dly_mod_target - dly_mod) * 0.05f;
            float back = (float)delay_samples + dly_mod;
            uint32_t whole = (uint32_t)back;
            float frac = back - (float)whole;
            uint32_t r0 = (delay_pos + DELAY_LEN - whole) & (DELAY_LEN - 1);
            float da = (float)delay_line[r0], db = (float)delay_line[(r0 - 1) & (DELAY_LEN - 1)];
            float raw = (da + (db - da) * frac) * (1.0f / 32768.0f);
            if (tone_coef < 1.0f) {
                delay_lp += (raw - delay_lp) * tone_coef;
                raw = delay_lp;
            }
            delay_out = raw;
            float shim = 0.0f;
            if (shimmer_amt > 0.0f) {
                shim_tape.w = delay_pos;
                shim = jt_grains_next(&grains, &shim_tape) * shimmer_amt;
            }
            delay_line[delay_pos] = (int16_t)(sclip(0.5f * (half_dry + dry) + delay_out * delay_feed + shim * 0.25f) * 32000.0f);
            if (++delay_pos >= DELAY_LEN) delay_pos = 0;
            reverb_prev = reverb_now;
            reverb_now = reverb_fast(&reverb, input + shim * 1.2f);
            float x = wet + reverb_prev * mix_rev;
            out[i] = (int16_t)(sclip(limit_on ? limit_sample(x) : x) * 30000.0f);
            reverb_phase = 0;
        }
    }
}

static void render(int16_t *out, int n) {
    static uint32_t sequence_note_active;

    const uint32_t t_start = cycle_count();
    /* When the last block used more than 85 % of the time, let the voices that are fading out fade
     * four times faster until it is under 60 %. A tail that is cut short costs less than a glitch. */
    {
        const uint32_t budget = (170000000u / JT_SAMPLE_RATE) * (uint32_t)JT_AUDIO_BLOCK;
        if (load_last > budget / 100u * 85u) shed = 1;
        else if (load_last < budget / 100u * 60u) shed = 0;
        /* The emergency brake. A block that takes the whole of its time leaves nothing for the main
         * loop, which then never sees the next note-off or the buttons: the synth hangs with the
         * notes stuck. Over 92 %, one voice is dropped per block, a releasing one first and then
         * the quietest, until the load is back. */
        if (load_last > budget / 100u * 92u) {
            int victim = -1;
            float lowest = 1e9f;
            for (int v = 0; v < VOICES; v++) {
                if (voices[v].amp.stage == 0) continue;
                float score = voices[v].amp.level + (voices[v].amp.stage == 3 ? 0.0f : 10.0f);
                if (score < lowest) { lowest = score; victim = v; }
            }
            if (victim >= 0) {
                voices[victim].amp.stage = 0;
                voices[victim].amp.level = 0.0f;
                voices[victim].owner = -1;
            }
        }
    }

    {
        uint8_t ev[4];
        const uint32_t now = audio_samples;
        while (jt_midi_get(ev)) clk_event(ev, now);
        if (ext && now - clk.last > CLK_GONE) {                 /* the clock stopped: so does the sequencer */
            ext = 0;
            clk.n = 0;
            if (transport) {
                transport = 0;
                stop_pending = 1;
            }
        }
        if (!ext && clk.start_new && now - clk.start_at >= START_WAIT) {      /* a start and no clock: the panel's tempo */
            clk.start_new = 0;
            if (clk.start == 0xFA) start_pending = 1;
            transport = 1;
            clk.start = 0;
        }
    }
    audio_samples += (uint32_t)n;
    const uint32_t tempo_now = ext ? ext_bpm : tempo;
    uint32_t step_samples = ext ? (uint32_t)ext_step_samples : (uint32_t)(JT_SAMPLE_RATE * 15u) / tempo;
    if (step_samples < 1) step_samples = 1;
    uint32_t arp_step = step_samples * ARP_NUM[g_arp_rate & 3] / ARP_DEN[g_arp_rate & 3];
    if (arp_step < 2) arp_step = 2;
    uint32_t arp_gate = arp_step * 6u / 10u;
    const uint32_t arp_fire = ext ? 0x7FFFFFFFu : arp_step;      /* under a clock only a tick starts a note */

    float detune = (float)patch.detune * 0.000076f;
    float sub_gain = (float)patch.sub * 0.0032f;
    float motion = patch.motion_on ? (float)patch.motion * 0.01f : 0.0f;
    float filter_env = patch.fenv_on ? (float)patch.fenv_amt * 0.4f : 0.0f;
    float mix_rev = rev_mix;
    if (patch.shimmer && mix_rev < 0.3f) mix_rev = 0.3f;      /* the shimmer is heard through the reverb */
    float base_cut = 38.0f + (float)cutoff_control * 0.072f + (float)bright_offset;
    float resonance = (float)resonance_control * (0.85f / 1000.0f);
    float mod = (float)mod_wheel * (1.0f / 127.0f);
    float channel_press = (float)channel_pressure * (1.0f / 127.0f);
    float breath = jt_lfo_next(&filter_lfo) * 2.5f * motion;
    float vibrato_lfo = jt_lfo_next(&pitch_lfo);
    float peak_env = 0.0f, peak_fe = 0.0f;
    /* The filter envelope that decays by itself: 0.2 + 0.8 * 2^(-t * decay_rate). */
    float decay_rate = patch.fdec ? 1.4427f / (0.04f * jt_exp2((float)patch.fdec * 0.07f)) : 0.0f;
    float poly_mod = ((float)patch.pmod - 50.0f) * 0.16f;       /* semitones at the start */
    float interval = (float)((int)patch.interval - 12);
    /* Overdrive: push the voice into the clipper harder, then bring the level back. */
    float drive_in = 1.0f + (float)patch.drive * 0.1f;
    float drive_bias = (float)patch.drive * 0.002f;     /* lopsided clipping adds even harmonics */
    float drive_dc = jt_softclip(drive_bias);
    float drive_out = 1.0f;
    /* Destroy: gain into a wavefold and then a hard clip, aliasing and all. */
    float destroy_in = 1.0f + (float)patch.destroy * 0.12f;
    float destroy_out = 1.0f;
    float delay_mix = (float)patch.delay * 0.006f;
    float delay_feed = (float)patch.dfeed * 0.0078f;
    uint32_t delay_samples = 960u + (uint32_t)patch.dtime * 30u;

    /* The effects that sit on the summed voices. Each LFO moves once a block and the values
     * that matter are ramped across the block, so nothing steps. */
    float block_s = (float)n / SR;
    float crush_amt = (float)patch.crush * 0.01f;
    float chorus_amt = (float)patch.chorus * 0.01f;
    float flange_amt = (float)patch.flange * 0.01f;
    float phaser_amt = (float)patch.phaser * 0.01f;
    float trem_depth = (float)patch.tremolo * 0.008f;
    float shimmer_amt = (float)patch.shimmer * 0.01f;
    float wobble_amt = (float)patch.wobble * 0.01f;
    float tone_coef = patch.dtone ? jt_exp2(-(float)patch.dtone * 0.033f) : 1.0f;
    float crush_levels = jt_exp2(12.0f - (float)patch.crush * 0.07f);
    uint32_t crush_hold = 1u + (uint32_t)((float)patch.crush * 0.08f);
    float chorus_step[3] = {0, 0, 0}, flange_step = 0.0f, trem_step = 0.0f, ph_a = 0.0f;
    float ring_amt = (float)patch.ring * 0.01f;
    float ring_inc = ring_amt > 0.0f ? jt_note_hz(last_note >= 0.0f ? last_note : 60.0f) * 1.4142f / SR : 0.0f;
    float gate_depth = (float)patch.gate * 0.0095f, gate_target = 1.0f;
    if (gate_depth > 0.0f) {
        /* sixteenths of the tempo: tempo / 15 a second. A fixed rhythm; the steps that are off
         * drop to 1 - depth, and the gain glides there in about 3 ms so nothing clicks. */
        gate_pos += (float)tempo_now * (1.0f / 15.0f) * block_s;
        if (gate_pos >= 16.0f) gate_pos -= 16.0f;
        gate_target = (GATE_PATTERN >> (int)gate_pos) & 1 ? 1.0f : 1.0f - gate_depth;
    } else {
        gate_g = 1.0f;
    }
    float dly_mod_target = 0.0f, pitch_wobble = 0.0f;
    float drift_amt = (float)patch.drift * 0.01f;
    float sync_amt = (float)patch.sync * 0.01f;
    float pwm_amt = (float)patch.pwm * 0.01f;
    float noise_gain = (float)patch.noise * 0.006f;
    int drive_on = patch.drive != 0, destroy_on = patch.destroy != 0;
    int pulse_on = patch.pwm && patch.wave == WAVE_SQUARE;
    int super_on = patch.wave == WAVE_SUPER;
    if (pulse_on) {
        pwm_phase += 0.4f * jt_exp2(((float)patch.motion - 50.0f) * 0.02f) * block_s;
        if (pwm_phase >= 1.0f) pwm_phase -= 1.0f;
    }
    if (chorus_amt > 0.0f) {
        chorus_phase += 0.55f * block_s;
        if (chorus_phase >= 1.0f) chorus_phase -= 1.0f;
        float depth = 30.0f + 110.0f * chorus_amt;
        for (int k = 0; k < 3; k++) {
            float ph = chorus_phase + (float)k * (1.0f / 3.0f);
            if (ph >= 1.0f) ph -= 1.0f;
            float target = 400.0f + depth * jt_sin(ph);
            if (chorus_d[k] == 0.0f) chorus_d[k] = target;
            chorus_step[k] = (target - chorus_d[k]) * (1.0f / (float)n);
        }
    } else {
        chorus_d[0] = chorus_d[1] = chorus_d[2] = 0.0f;     /* the next switch-on starts at its own delay */
    }
    if (flange_amt > 0.0f) {
        flange_phase += 0.27f * block_s;
        if (flange_phase >= 1.0f) flange_phase -= 1.0f;
        float target = 20.0f + (0.5f + 0.5f * jt_sin(flange_phase)) * 100.0f;
        if (flange_d == 0.0f) flange_d = target;
        flange_step = (target - flange_d) * (1.0f / (float)n);
    } else {
        flange_d = 0.0f;
    }
    if (phaser_amt > 0.0f) {
        phaser_phase += 0.18f * block_s;
        if (phaser_phase >= 1.0f) phaser_phase -= 1.0f;
        float hz = 250.0f * jt_exp2(1.6f + 1.6f * jt_sin(phaser_phase));     /* 250 Hz to 2.3 kHz */
        float w = 3.14159f * hz / SR;
        ph_a = (1.0f - w) / (1.0f + w);
    } else {
        ap_x[0] = ap_x[1] = ap_x[2] = ap_x[3] = ap_y[0] = ap_y[1] = ap_y[2] = ap_y[3] = ph_last = 0.0f;
    }
    if (trem_depth > 0.0f) {
        trem_phase += (float)tempo_now * (1.0f / 30.0f) * block_s;              /* eighth notes */
        if (trem_phase >= 1.0f) trem_phase -= 1.0f;
        float target = 1.0f - trem_depth * (0.5f + 0.5f * jt_sin(trem_phase));
        trem_step = (target - trem_g) * (1.0f / (float)n);
    } else {
        trem_g = 1.0f;
    }
    if (wobble_amt > 0.0f) {
        wow_phase += 0.55f * block_s;
        if (wow_phase >= 1.0f) wow_phase -= 1.0f;
        flutter_phase += 6.3f * block_s;
        if (flutter_phase >= 1.0f) flutter_phase -= 1.0f;
        float wow = jt_sin(wow_phase), flutter = jt_sin(flutter_phase);
        pitch_wobble = wobble_amt * (0.07f * wow + 0.012f * flutter);        /* semitones: about 7 cents at most */
        dly_mod_target = wobble_amt * (24.0f * wow + 2.5f * flutter);        /* samples at 16 kHz */
    }
    /* Distortion: the gain grows with the square of the knob, so the first half is crunch and the second half is
     * saturation; the level comes down as the gain goes up, so the loudness stays about the same. DST DARK moves the
     * speaker's cutoff from 5.5 kHz to 1 kHz. */
    const int dist_on = patch.dist != 0;
    float dist_amt = (float)patch.dist * 0.01f;
    float dist_gain = 1.0f + 40.0f * dist_amt * dist_amt;
    float dist_bias = 0.12f * dist_amt;
    float q = 1.0f - dist_amt, q2 = q * q, q4 = q2 * q2;
    float dist_comp = 0.30f - 0.06f * dist_amt + 0.30f * q4 * q4;     /* about the level of the clean sound at every setting */
    float dist_lp = 1.0f - jt_exp2(-(5500.0f * jt_exp2(-(float)patch.distdark * 0.025f)) * 0.000283f);
    if (!dist_on) dist_dc = dist_l1 = dist_l2 = 0.0f;
    int limit_on = patch.limit != 0;
    if (limit_on) {
        lim_th = 0.9f - (float)patch.limit * 0.0065f;
        lim_makeup = 1.0f + (float)patch.limit * 0.007f;
    } else {
        lim_th = 1.0f;
        lim_makeup = 1.0f;
    }

    /* Sequencer steps and arpeggiator notes start here, at the top of the block and before the
     * voices' pitches and filters are worked out for it: up to 2 ms early, and with the right
     * settings from the first sample. The counters still advance one sample at a time. */
    for (int i = 0; i < n; i++) {
        if (stop_pending) {
            sequence_note_off();
            sequence_note_active = 0;
            stop_pending = 0;
        }
        if (start_pending) {
            sequence_note_off();
            sequence_note_active = 0;
            start_pending = 0;
            if (ext) {
                step_index = STEPS - 1;             /* under a clock the next sixteenth tick plays step 1 */
            } else {
                sample_in_step = 0;
                step_index = 0;
                playing_step = step_index;
                start_step((int)step_index);
                sequence_note_active = (uint32_t)step_active((int)step_index);
            }
        } else if (!ext && transport && ++sample_in_step >= step_samples) {
            sample_in_step -= step_samples;
            step_index = (step_index + 1) & (STEPS - 1);
            playing_step = step_index;
            start_step((int)step_index);
            sequence_note_active = (uint32_t)step_active((int)step_index);
        }
        if (ext) {
            sample_in_step++;                       /* the note's length counts from the tick */
            if (ext_step_due) {
                ext_step_due--;
                sample_in_step = 0;
                if (transport) {
                    step_index = (step_index + 1) & (STEPS - 1);
                    playing_step = step_index;
                    start_step((int)step_index);
                    sequence_note_active = (uint32_t)step_active((int)step_index);
                }
            }
            if (ext_arp_due) {                      /* the arpeggiator plays on the ticks, not on a count of its own */
                ext_arp_due--;
                arp_count = arp_fire;
            }
        }

        if (g_arp && arp_any) {
            if (++arp_count >= arp_fire) {
                arp_count = 0;
                arp_release();
                arp_start();
            } else if (arp_open && arp_count >= arp_gate) {
                arp_release();
            }
        } else {
            arp_release();
            arp_count = ext ? 0 : arp_step;  /* the first note of the next gesture starts at once; under a clock, on a tick */
            arp_fresh = 1;
        }

        uint32_t gate_samples = step_samples * 72u / 100u;
        if (sequence_note_active && sample_in_step >= gate_samples) {
            sequence_note_off();
            sequence_note_active = 0;
        }
    }

    const uint32_t t_ev = cycle_count();
    for (int v = 0; v < VOICES; v++) {
        voice_t *voice = &voices[v];
        voice->note += (voice->target - voice->note) * voice->glide;
        if (voice->target - voice->note < 0.01f && voice->target - voice->note > -0.01f)
            voice->note = voice->target;
        float pressure = channel_press;
        if (voice->owner >= 0 && voice->pressure > pressure) pressure = voice->pressure;
        float vibrato_depth = motion * 0.12f + mod * 0.28f + pressure * 0.12f;
        float vibrato = voice->owner >= 0 && voice->held_samples >= JT_SAMPLE_RATE / 3
            ? vibrato_lfo * vibrato_depth : 0.0f;
        float shape = voice->amp.level, bend = 0.0f;
        if (decay_rate > 0.0f) {
            float decay = jt_exp2(-(float)voice->held_samples * (1.0f / SR) * decay_rate);
            float gate = voice->amp.level * 8.0f;
            if (gate > 1.0f) gate = 1.0f;
            shape = (0.2f + 0.8f * decay) * gate;
            bend = decay * poly_mod;
            if (shape > peak_fe) peak_fe = shape;
        }
        if (drift_amt > 0.0f) {
            voice->drift_p += (jt_rand() - voice->drift_p) * 0.0008f;
            voice->drift_c += (jt_rand() - voice->drift_c) * 0.0008f;
        }
        if (pulse_on) {
            float ph = pwm_phase + (float)v * 0.125f;
            if (ph >= 1.0f) ph -= 1.0f;
            voice->pw = 0.5f + 0.4f * pwm_amt * jt_sin(ph);
        }
        float pitch = voice->note + vibrato + pitch_wobble + voice->drift_p * drift_amt * 12.0f;
        float spread = detune * voice->detune_mul;
        if (super_on) spread *= 2.4f;           /* the outer saws of a supersaw sit up to 2 % away at the top */
        float sweep = sync_amt > 0.0f ? sync_amt * (4.0f + 26.0f * shape) : 0.0f;
        const float base_hz = jt_note_hz(pitch + bend);
        jt_osc_hz(&voice->osc[0], base_hz * (1.0f - spread), SR);
        if (super_on) {
            static const float SUPER_AT[5] = {-0.6f, -0.25f, 0.0f, 0.25f, 0.6f};
            for (int k = 0; k < 5; k++) voice->xi[k] = base_hz * (1.0f + SUPER_AT[k] * spread) * (1.0f / SR);
        }
        jt_osc_hz(&voice->osc[1], jt_note_hz(pitch + interval + sweep) * (1.0f + spread), SR);
        jt_osc_hz(&voice->osc[2], jt_note_hz(pitch) * 0.5f, SR);
        float env = shape * filter_env;
        float velocity_open = (voice->velocity - 0.5f) * 18.0f;
        float key_track = (voice->note - 60.0f) * 0.45f;
        float wheel_open = mod * 22.0f + pressure * 10.0f;
        float cutoff = base_cut + key_track + velocity_open + voice->filter_offset +
            breath + env + wheel_open + voice->drift_c * drift_amt * 20.0f;
        jt_svf_set(&voice->filter, jt_note_hz(cutoff), resonance, SR);
    }

    const uint32_t t_ctl = cycle_count();
    float mixbuf[JT_AUDIO_BLOCK];
    for (int i = 0; i < n; i++) mixbuf[i] = 0.0f;
    {
        vmix_t P;
        P.sub_gain = sub_gain;
        P.noise_gain = noise_gain;
        P.sync_amt = sync_amt;
        P.drive_in = drive_in;
        P.drive_bias = drive_bias;
        P.drive_dc = drive_dc;
        P.drive_out = drive_out;
        P.destroy_in = destroy_in;
        P.destroy_out = destroy_out;
        P.release_boost = shed ? 4.0f : 1.0f;
        P.wave = patch.wave == WAVE_SUPER ? WAVE_SAW : patch.wave;      /* a supersaw is saws */
        P.super = (uint8_t)super_on;
        P.pulse = (uint8_t)pulse_on;
        P.drive_on = (uint8_t)drive_on;
        P.destroy_on = (uint8_t)destroy_on;
        for (int v = 0; v < VOICES; v++) {
            voice_t *voice = &voices[v];
            if (voice->owner >= 0) voice->held_samples += (uint32_t)n;
            if (voice->amp.stage != 0) mix_voice(voice, mixbuf, n, &P, &peak_env);
        }
    }

    const uint32_t t_vox = cycle_count();
    FX.dist_on = dist_on;
    FX.dist_gain = dist_gain;
    FX.dist_bias = dist_bias;
    FX.dist_comp = dist_comp;
    FX.dist_lp = dist_lp;
    FX.crush_amt = crush_amt;
    FX.crush_levels = crush_levels;
    FX.ring_amt = ring_amt;
    FX.ring_inc = ring_inc;
    FX.phaser_amt = phaser_amt;
    FX.ph_a = ph_a;
    FX.flange_amt = flange_amt;
    FX.flange_step = flange_step;
    FX.chorus_amt = chorus_amt;
    FX.trem_depth = trem_depth;
    FX.trem_step = trem_step;
    FX.gate_depth = gate_depth;
    FX.gate_target = gate_target;
    FX.delay_mix = delay_mix;
    FX.delay_feed = delay_feed;
    FX.mix_rev = mix_rev;
    FX.tone_coef = tone_coef;
    FX.dly_mod_target = dly_mod_target;
    FX.shimmer_amt = shimmer_amt;
    FX.crush_hold = crush_hold;
    FX.delay_samples = delay_samples;
    FX.limit_on = limit_on;
    FX.chorus_step[0] = chorus_step[0];
    FX.chorus_step[1] = chorus_step[1];
    FX.chorus_step[2] = chorus_step[2];
    effects_block(out, mixbuf, n);
    filter_envelope = decay_rate > 0.0f ? peak_fe : peak_env;
    {
        const uint32_t t_end = cycle_count();
        const uint32_t took = t_end - t_start;
        load_last = took;
        if (took > load_peak) load_peak = took;
        const uint32_t sec[4] = {t_ev - t_start, t_ctl - t_ev, t_vox - t_ctl, t_end - t_vox};
        for (int k = 0; k < 4; k++)
            if (sec[k] > sec_max[k]) sec_max[k] = sec[k];
    }
}

/* ---- panel ---- */

enum {
    BTN_OSC = 1u << 0,
    BTN_LFO = 1u << 1,
    BTN_FILTER = 1u << 2,
    BTN_AMP = 1u << 3,
    BTN_ARP = 1u << 4,
    BTN_SETTINGS = 1u << 5,
    BTN_SELECT = 1u << 6
};
#define BTN_FUNCTIONS 0x3Fu     /* the six lit buttons; the bits match JT_LED_* */

static uint8_t panel_read(void) {
    uint8_t data[6];
    uint8_t keys = jt_keys_raw(data);
    uint8_t result = 0;
    if (jt_button_osc()) result |= BTN_OSC;
    if (keys & JT_KEY_LFO) result |= BTN_LFO;
    if (keys & JT_KEY_FILTER) result |= BTN_FILTER;
    if (keys & JT_KEY_AMP) result |= BTN_AMP;
    if (keys & JT_KEY_ARP) result |= BTN_ARP;
    if (jt_button_settings()) result |= BTN_SETTINGS;
    if (keys & JT_KEY_SELECT) result |= BTN_SELECT;
    return result;
}

static int clamp(int value, int lo, int hi) {
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

/* ---- text on the display ---- */

static char *put(char *d, const char *s) {
    while (*s) *d++ = *s++;
    *d = 0;
    return d;
}

static char *put3(char *d, int v) {
    v = clamp(v, 0, 999);
    d[0] = (char)('0' + v / 100);
    d[1] = (char)('0' + v / 10 % 10);
    d[2] = (char)('0' + v % 10);
    d[3] = 0;
    return d + 3;
}

static void note_name(int note, char *out) {
    static const char *const names[12] = {
        "C ", "C#", "D ", "D#", "E ", "F ", "F#", "G ", "G#", "A ", "A#", "B "
    };
    int pitch = note % 12;
    if (pitch < 0) pitch += 12;
    out[0] = names[pitch][0];
    out[1] = names[pitch][1];
    out[2] = (char)('0' + (note / 12 - 1) % 10);
    out[3] = 0;
}

/* One message on the display for a while: a big word, then a bar and a number or a line. */
static char view_title[9], view_sub[17], view_num[5];
static int view_bar = -1;
static uint32_t view_until;

static uint32_t now_ms(void) {
    return audio_samples / (JT_SAMPLE_RATE / 1000);
}

static void view_text(const char *title, const char *sub, int bar, const char *num) {
    put(view_title, title);
    put(view_sub, sub);
    put(view_num, num);
    view_bar = bar;
}

static void view(const char *title, const char *sub, int bar, const char *num, uint32_t ms) {
    view_text(title, sub, bar, num);
    view_until = now_ms() + ms;
}

static void view_value(const char *title, int value) {
    char num[5];
    put3(num, value);
    view(title, "", value, num, 1200);
}

static void rect(int x0, int y0, int x1, int y1, bool fill) {
    if (fill) {
        for (int y = y0; y <= y1; y++) jt_oled_line(x0, y, x1, y, true);
    } else {
        jt_oled_line(x0, y0, x1, y0, true);
        jt_oled_line(x0, y1, x1, y1, true);
        jt_oled_line(x0, y0, x0, y1, true);
        jt_oled_line(x1, y0, x1, y1, true);
    }
}

static void clear_rect(int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; y++) jt_oled_line(x0, y, x1, y, false);
}

/* The 16 touch keys as a piano: ten white keys, six black ones on the joins. A lit key is
 * filled. Drawn like this the keys were read correctly on the synth (see simon). */
static void draw_piano(uint16_t lit) {
    static const uint8_t white[10] = {0, 1, 3, 5, 6, 8, 10, 12, 13, 15};
    static const uint8_t black_key[6] = {2, 4, 7, 9, 11, 14};
    static const uint8_t black_left[6] = {1, 2, 4, 5, 6, 8};       /* white key to the left */
    for (int w = 0; w < 10; w++) {
        int x = 4 + w * 12;
        rect(x, 24, x + 12, 31, false);
        if (lit & JT_KEYBOARD_BIT(white[w])) rect(x + 1, 26, x + 11, 30, true);
    }
    for (int b = 0; b < 6; b++) {
        int x = 4 + (black_left[b] + 1) * 12 - 3;
        clear_rect(x, 24, x + 6, 29);
        rect(x, 24, x + 6, 29, (lit & JT_KEYBOARD_BIT(black_key[b])) != 0);
    }
}

static int patch_differs(const patch_t *a, const patch_t *b) {
    const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
    for (unsigned i = 0; i < sizeof(patch_t); i++)
        if (x[i] != y[i]) return 1;
    return 0;
}

static void preset_name(int preset, char *out) {
    const char *name = is_user(preset) ? "USER 00" : PRESET[table_index(preset)].name;
    int i = 0;
    while (name[i]) {
        out[i] = name[i];
        i++;
    }
    out[i] = 0;
    if (is_user(preset)) {
        int n = ORDER[preset] - USER_FIRST + 1;
        out[5] = (char)('0' + n / 10);
        out[6] = (char)('0' + n % 10);
    }
}

static void draw_view(void) {
    jt_oled_clear();
    jt_oled_text_big(0, 0, view_title, 2);
    if (view_bar >= 0) {
        int fill = clamp(view_bar, 0, 100) * 94 / 100;
        rect(0, 18, 95, 29, false);
        if (fill > 0) rect(2, 20, 1 + fill, 27, true);
        jt_oled_text(104, 20, view_num);
    } else {
        jt_oled_text(0, 20, view_sub);
    }
    jt_oled_flush();
}

static void draw_play(int preset, int octave, int latch, uint16_t lit) {
    char row[17];
    for (int i = 0; i < 16; i++) row[i] = ' ';
    row[16] = 0;
    if (g_scale) row[3] = 'S';
    if (g_arp) row[13] = 'A';
    row[0] = (char)('0' + (preset + 1) / 10);
    row[1] = (char)('0' + (preset + 1) % 10);
    if (patch_differs(&patch, &base)) row[2] = '*';
    for (int i = 0; i < 3; i++) row[4 + i] = family(preset)[i];
    row[8] = 'O';
    row[9] = 'C';
    row[10] = 'T';
    row[11] = octave < 0 ? '-' : '+';
    row[12] = (char)('0' + (octave < 0 ? -octave : octave));
    if (latch) {
        row[14] = 'L';
        row[15] = 'T';
    } else if (transport) {
        row[14] = 'S';
        row[15] = 'Q';
    }
    char name[9];
    preset_name(preset, name);
    jt_oled_clear();
    jt_oled_text_big(0, 0, name, 2);
    jt_oled_text(0, 16, row);
    draw_piano(lit);
    jt_oled_flush();
}

static void draw_seq(int selected, int bpm, int preset) {
    char line[17];
    char *d = put(line, ext ? (transport ? "EXT RUN " : "EXT STOP ") : transport ? "SEQ RUN " : "SEQ STOP ");
    d = put3(d, ext ? (int)ext_bpm : bpm);
    put(d, "BPM");
    jt_oled_clear();
    jt_oled_text(0, 0, line);

    d = put(line, "S");
    d[0] = (char)('0' + (selected + 1) / 10);
    d[1] = (char)('0' + (selected + 1) % 10);
    d[2] = ' ';
    d[3] = 0;
    d += 3;
    if (step_active(selected)) {
        char note[4];
        note_name(60 + pattern[selected], note);
        d = put(d, note);
    } else {
        d = put(d, "---");
    }
    d = put(d, " ");
    char name[9];
    preset_name(preset, name);
    put(d, name);
    jt_oled_text(0, 8, line);

    for (int i = 0; i < STEPS; i++) {
        if (step_active(i)) {
            int height = 2 + (pattern[i] + 12) * 9 / 36;
            for (int y = 31 - height; y < 31; y++)
                jt_oled_line(i * 8 + 2, y, i * 8 + 5, y, true);
        } else {
            jt_oled_line(i * 8 + 3, 30, i * 8 + 4, 30, true);
        }
        if (i == selected) rect(i * 8 + 2, 16, i * 8 + 5, 17, true);
        if (transport && i == (int)playing_step) jt_oled_line(i * 8, 19, i * 8 + 7, 19, true);
    }
    jt_oled_flush();
}

/* ---- presets and their storage ---- */

static int preset_index;

static void factory_patch(int preset, patch_t *p) {
    uint8_t *d = (uint8_t *)p;
    const int user = is_user(preset), t = user ? 0 : table_index(preset);
    const uint8_t *core = (const uint8_t *)(user ? &INIT_CORE : &PRESET[t].core);
    const uint8_t *fx = user ? 0 : (const uint8_t *)&PRESET_FX[t];
    const uint8_t *ex = user ? 0 : (const uint8_t *)&PRESET_EX[t];
    for (unsigned i = 0; i < sizeof(core_t); i++) d[i] = core[i];
    for (unsigned i = 0; i < sizeof(fx_t); i++) d[sizeof(core_t) + i] = fx ? fx[i] : 0;
    for (unsigned i = 0; i < sizeof(ex_t); i++) d[sizeof(core_t) + sizeof(fx_t) + i] = ex ? ex[i] : 0;   /* ADSR and voice limit */
}

static int patch_valid(const patch_t *p) {
    const uint8_t *b = (const uint8_t *)p;
    for (unsigned i = 0; i < sizeof *p; i++)
        if (b[i] > 100) return 0;
    return p->wave < WAVES && p->env < ENVS && p->interval <= 24 && p->fenv_on <= 1 && p->motion_on <= 1 && p->ecustom <= 1 && p->voices <= VOICES;
}

/* Saved tweaks come from the EEPROM every time (about 7 ms), so no copy of them lives in RAM. */
static void load_preset(int preset) {
    patch_t p;
    uint16_t at = save_at(preset);
    factory_patch(preset, &base);
    p = base;       /* a record of the earlier layout fills only its 34 bytes; the ADSR fields stay 0 */
    if ((jt_store_load(at, SAVE_TAG, &p, SAVED_BYTES) || jt_store_load(at, SAVE_TAG_V6, &p, V6_BYTES) ||
         jt_store_load(at, SAVE_TAG_V5, &p, V5_BYTES)) && patch_valid(&p))
        base = p;
    {   /* the fields after the first 40 come from their own record, if there is one */
        uint8_t extra[sizeof(patch_t) - SAVED_BYTES];
        for (unsigned i = 0; i < sizeof extra; i++) extra[i] = ((const uint8_t *)&base)[SAVED_BYTES + i];
        if (jt_store_load(extra_at(preset), EXTRA_TAG, extra, (int)sizeof extra)) {
            int ok = 1;
            for (unsigned i = 0; i < sizeof extra; i++) ok &= extra[i] <= 100;
            if (ok)
                for (unsigned i = 0; i < sizeof extra; i++) ((uint8_t *)&base)[SAVED_BYTES + i] = extra[i];
        }
    }
    preset_index = preset;
    jt_irq_off();
    bright_offset = is_user(preset) ? 0 : PRESET[table_index(preset)].bright;
    patch = base;
    patch_changed();
    jt_irq_on();
}

static void save_tweaks(int preset) {
    if (jt_store_save(save_at(preset), SAVE_TAG, &patch, SAVED_BYTES) &&
        jt_store_save(extra_at(preset), EXTRA_TAG, (const uint8_t *)&patch + SAVED_BYTES, (int)(sizeof patch - SAVED_BYTES))) {
        base = patch;
        view("SAVED", "", -1, "", 1000);
    } else {
        view("SAVE ERR", "", -1, "", 1500);
    }
}

static void forget_tweaks(int preset) {
    static const uint8_t blank[SAVED_BYTES + 8], blank_extra[EXTRA_STRIDE];
    jt_store_write(save_at(preset), blank, (int)sizeof blank);
    jt_store_write(extra_at(preset), blank_extra, (int)sizeof blank_extra);
    load_preset(preset);
    view("FACTORY", "", -1, "", 1000);
}

/* ---- performance state ---- */

static int octave;
static int latch;
static int seq_page;
static int menu;                    /* the global menu is open */
static int menu_item;
#define PATCH_ITEMS 23          /* the menu items that edit the patch; the rest are playing settings */
#define MENU_ITEMS (PATCH_ITEMS + 6)
static int setup_dirty;
static int selected_step;
static int bpm = 86;
static uint16_t latched_keys;       /* keys let go while latch was on: still sounding */
static uint16_t sounding_keys;      /* keys down that started a note */

/* The 16 keys as notes. With a scale chosen every key is a note of that scale, in order from the
 * root, so nothing sounds wrong; without one they are the 16 semitones from B2. */
static const struct { uint8_t len, step[8]; } SCALE[9] = {
    {0, {0}},
    {7, {0, 2, 4, 5, 7, 9, 11}},        /* major */
    {7, {0, 2, 3, 5, 7, 8, 10}},        /* natural minor */
    {7, {0, 2, 3, 5, 7, 9, 10}},        /* dorian */
    {7, {0, 2, 4, 6, 7, 9, 11}},        /* lydian */
    {7, {0, 1, 3, 5, 7, 8, 10}},        /* phrygian */
    {5, {0, 2, 4, 7, 9}},               /* major pentatonic */
    {5, {0, 3, 5, 7, 10}},              /* minor pentatonic */
    {7, {0, 2, 3, 5, 7, 8, 11}},        /* harmonic minor */
};

static const struct { uint8_t n; int8_t iv[4]; } CHORD[10] = {
    {1, {0}}, {2, {0, 12}}, {2, {0, 7}}, {3, {0, 7, 12}}, {3, {0, 4, 7}},
    {3, {0, 3, 7}}, {3, {0, 5, 7}}, {4, {0, 4, 7, 11}}, {4, {0, 3, 7, 10}}, {4, {0, 4, 7, 14}},
};

static int degree_note(int degree) {
    int len = SCALE[g_scale].len;
    return 48 + g_root + 12 * (degree / len) + SCALE[g_scale].step[degree % len];
}

static int key_pitch(int k) {
    return clamp((g_scale ? degree_note(k) : 47 + k) + 12 * octave, 0, 127);
}

/* The notes one key plays: itself, or a chord on it. TRIAD and SEVENTH stack thirds inside the scale. */
static int chord_notes(int k, int *notes) {
    int c = g_chord;
    if (c >= 10 && g_scale) {
        int n = c == 10 ? 3 : 4;
        for (int j = 0; j < n; j++) notes[j] = clamp(degree_note(k + 2 * j) + 12 * octave, 0, 127);
        return n;
    }
    if (c >= 10) c = c == 10 ? 4 : 7;
    int root = key_pitch(k);
    for (int j = 0; j < CHORD[c].n; j++) notes[j] = clamp(root + CHORD[c].iv[j], 0, 127);
    return CHORD[c].n;
}

static void key_on(int k) {
    int notes[4], n = chord_notes(k, notes);
    key_note[k] = notes[0];
    if (g_arp) return;                      /* the arpeggiator plays it */
    jt_irq_off();
    for (int j = 0; j < n; j++) note_on(notes[j], 100, KEY_OWNER(k, j));
    jt_irq_on();
    jt_midi_send(0x90, (uint8_t)notes[0], 100);
}

static void key_off(int k) {
    jt_irq_off();
    for (int j = 0; j < 4; j++) note_off(KEY_OWNER(k, j));
    jt_irq_on();
    jt_midi_send(0x80, (uint8_t)key_note[k], 0);
}

static const char *const ARP_NAME[5] = {"OFF", "UP", "DOWN", "UP DOWN", "RANDOM"};

/* What the arpeggiator has to play: the touch keys, and the notes on USB MIDI. */
static void arp_refresh(void) {
    uint32_t any = arp_mask;
    jt_irq_off();
    for (int i = 0; i < 4; i++) {
        midi_arp[i] = midi_down[i] | midi_latched[i];
        any |= midi_arp[i];
    }
    arp_any = any != 0;
    jt_irq_on();
}

/* Turning the arpeggiator on hands the held keys, and the notes held on USB MIDI, to it; turning it off plays them again. */
static void arp_mode_changed(int was_on) {
    uint16_t keys = (uint16_t)(sounding_keys | latched_keys);
    if (g_arp) arp_last = g_arp;
    for (int n = 0; n < 128; n++) {
        if (!(midi_down[n >> 5] & (1u << (n & 31)))) continue;
        jt_irq_off();
        if (g_arp && !was_on) note_off(32 + n);
        else if (!g_arp && was_on) note_on(n, 100, 32 + n);
        jt_irq_on();
    }
    if (!g_arp) for (int i = 0; i < 4; i++) midi_latched[i] = 0;      /* a latched USB note has nothing to sound on without the arpeggiator */
    for (int k = 0; k < JT_KEYBOARD_KEYS; k++) {
        if (!(keys & JT_KEYBOARD_BIT(k))) continue;
        if (g_arp && !was_on) {
            jt_irq_off();
            for (int j = 0; j < 4; j++) note_off(KEY_OWNER(k, j));
            jt_irq_on();
        } else if (!g_arp && was_on) {
            int notes[4], n = chord_notes(k, notes);
            jt_irq_off();
            for (int j = 0; j < n; j++) note_on(notes[j], 100, KEY_OWNER(k, j));
            jt_irq_on();
        }
    }
    arp_refresh();
}

/* The setup record: what is not part of a preset. Saved when the menu closes and when the
 * sequence page is left, so a power cycle keeps your scale, arpeggio, tempo and sequence. */
typedef struct {
    uint8_t scale, root, chord, arp, arp_rate, arp_oct, bpm;
    int8_t pattern[STEPS];
} setup_t;

static void setup_load(void) {
    setup_t st;
    if (!jt_store_load(SETUP_AT, SETUP_TAG, &st, (int)sizeof st)) return;
    if (st.scale > 8 || st.root > 11 || st.chord > 11 || st.arp > 4 || st.arp_rate > 3 ||
        st.arp_oct > 2 || st.bpm < 60 || st.bpm > 180)
        return;
    for (int i = 0; i < STEPS; i++)
        if (st.pattern[i] != REST_STEP && (st.pattern[i] < -12 || st.pattern[i] > 24)) return;
    g_scale = st.scale;
    g_root = st.root;
    g_chord = st.chord;
    g_arp = st.arp;
    if (g_arp) arp_last = g_arp;
    g_arp_rate = st.arp_rate;
    g_arp_oct = st.arp_oct;
    bpm = st.bpm;
    tempo = st.bpm;
    for (int i = 0; i < STEPS; i++) pattern[i] = st.pattern[i];
}

/* Returns 1 when it wrote the record. */
static int setup_save_if_dirty(void) {
    setup_t st;
    if (!setup_dirty) return 0;
    setup_dirty = 0;
    st.scale = g_scale;
    st.root = g_root;
    st.chord = g_chord;
    st.arp = g_arp;
    st.arp_rate = g_arp_rate;
    st.arp_oct = g_arp_oct;
    st.bpm = (uint8_t)bpm;
    for (int i = 0; i < STEPS; i++) st.pattern[i] = pattern[i];
    return jt_store_save(SETUP_AT, SETUP_TAG, &st, (int)sizeof st);
}

static void release_latched(void) {
    for (int k = 0; k < JT_KEYBOARD_KEYS; k++) {
        uint16_t bit = JT_KEYBOARD_BIT(k);
        if (latched_keys & bit) key_off(k);
    }
    latched_keys = 0;
    for (int i = 0; i < 4; i++) midi_latched[i] = 0;
    arp_refresh();
}

/* Turning SELECT while a function button is held sets how much of that function. */
static void adjust(int button, int clicks) {
    jt_irq_off();
    switch (button) {
    case 0:
        patch.detune = (uint8_t)clamp(patch.detune + 2 * clicks, 0, 100);
        view_value("DETUNE", patch.detune);
        break;
    case 1:
        patch.motion = (uint8_t)clamp(patch.motion + 2 * clicks, 0, 100);
        patch.motion_on = 1;
        set_motion();
        view_value("MOTION", patch.motion);
        break;
    case 2:
        patch.fenv_amt = (uint8_t)clamp(patch.fenv_amt + 2 * clicks, 0, 100);
        patch.fenv_on = 1;
        view_value("FILT ENV", patch.fenv_amt);
        break;
    case 3:
        patch.time = (uint8_t)clamp(patch.time + 2 * clicks, 0, 100);
        set_envelopes();
        view_value("ENV TIME", patch.time);
        break;
    case 4:
        if (seq_page) {
            char num[5];
            bpm = clamp(bpm + clicks, 60, 180);
            tempo = (uint32_t)bpm;
            setup_dirty = 1;
            put3(num, bpm);
            view("TEMPO", "", (bpm - 60) * 100 / 120, num, 1200);
        } else {
            patch.rev = (uint8_t)clamp(patch.rev + 2 * clicks, 0, 100);
            set_reverb();
            view_value("REVERB", patch.rev);
        }
        break;
    default:
        octave = clamp(octave + clicks, -2, 2);
        {
            char num[5] = {octave < 0 ? '-' : '+', (char)('0' + (octave < 0 ? -octave : octave)), 0, 0, 0};
            view("OCTAVE", "", (octave + 2) * 25, num, 1200);
        }
        break;
    }
    jt_irq_on();
}

static void tap(int button) {
    switch (button) {
    case 0:
        jt_irq_off();
        patch.wave = (uint8_t)((patch.wave + 1) % WAVES);
        set_waves();
        jt_irq_on();
        view(WAVE_NAME[patch.wave], "OSC WAVE", -1, "", 1000);
        break;
    case 1:
        patch.motion_on = !patch.motion_on;
        view("MOTION", patch.motion_on ? "ON" : "OFF", -1, "", 1000);
        break;
    case 2:
        patch.fenv_on = !patch.fenv_on;
        view("FILT ENV", patch.fenv_on ? "ON" : "OFF", -1, "", 1000);
        break;
    case 3:
        jt_irq_off();
        patch.env = (uint8_t)((patch.env + 1) % ENVS);
        patch.ecustom = 0;                  /* tapping AMP picks a shape again */
        set_envelopes();
        jt_irq_on();
        view(ENV[patch.env].name, "ENVELOPE", -1, "", 1000);
        break;
    case 4:
        if (seq_page) {
            jt_irq_off();
            if (transport) {
                transport = 0;
                stop_pending = 1;
            } else {
                transport = 1;
                start_pending = 1;
            }
            jt_irq_on();
            view(transport ? "RUN" : "STOP", "SEQUENCE", -1, "", 800);
        } else {
            /* a tap switches the arpeggiator on, in the mode last used (UP at first), or off; holding the button is latch */
            int was_on = g_arp != 0;
            g_arp = was_on ? 0 : arp_last;
            arp_mode_changed(was_on);
            setup_dirty = 1;
            view("ARP", ARP_NAME[g_arp], -1, "", 1000);
        }
        break;
    default:
        if (menu) {
            menu = 0;
            if (setup_save_if_dirty()) view("SETUP", "SAVED", -1, "", 900);
            else view("MENU", "CLOSED", -1, "", 600);
            break;
        }
        seq_page = !seq_page;
        view(seq_page ? "SEQUENCE" : "PLAY", "PAGE", -1, "", 800);
        if (!seq_page && setup_save_if_dirty()) view("SEQUENCE", "SAVED", -1, "", 900);
        break;
    }
}

/* The global menu: settings that are not worth a button of their own. The first 21 items edit
 * the playing patch, so SELECT held 1 to 3 s saves them with the preset like the other tweaks.
 * The last six are playing settings, kept in the setup record. */
static const char *const SCALE_NAME[9] = {"OFF", "MAJOR", "MINOR", "DORIAN", "LYDIAN", "PHRYGIAN",
                                          "MAJ PENT", "MIN PENT", "HARM MIN"};
static const char *const ROOT_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const CHORD_NAME[12] = {"OFF", "OCTAVE", "FIFTH", "FIFTH+OCT", "MAJOR", "MINOR",
                                           "SUS4", "MAJOR 7", "MINOR 7", "ADD 9", "TRIAD", "SEVENTH"};
static const char *const RATE_NAME[4] = {"1/8", "1/16", "1/32", "1/16 TRIP"};
static const char *const OCT_NAME[3] = {"1 OCTAVE", "2 OCTAVES", "3 OCTAVES"};

typedef struct {
    const char *name;               /* at most 8 characters: it is drawn 16 pixels high */
    uint8_t max, step;
    const char *const *labels;      /* words for a value, or 0 for a bar from 0 to 100 */
} menu_t;

static const menu_t MENU[MENU_ITEMS] = {
    {"DRIVE", 100, 2, 0},   {"DIST", 100, 2, 0},    {"DST DARK", 100, 2, 0}, {"DESTROY", 100, 2, 0},
    {"CRUSH", 100, 2, 0},   {"DELAY", 100, 2, 0},
    {"DLY TIME", 100, 2, 0}, {"DLY FEED", 100, 2, 0}, {"DLY DARK", 100, 2, 0}, {"TAPE", 100, 2, 0},
    {"CHORUS", 100, 2, 0},  {"FLANGER", 100, 2, 0}, {"PHASER", 100, 2, 0}, {"TREMOLO", 100, 2, 0},
    {"SHIMMER", 100, 2, 0}, {"LIMIT", 100, 2, 0},   {"NOISE", 100, 2, 0},  {"PWM", 100, 2, 0},
    {"SYNC", 100, 2, 0},    {"DRIFT", 100, 2, 0},   {"GLIDE", 100, 2, 0},   {"GATE", 100, 2, 0},
    {"RING", 100, 2, 0},
    {"SCALE", 8, 1, SCALE_NAME}, {"ROOT", 11, 1, ROOT_NAME}, {"CHORD", 11, 1, CHORD_NAME},
    {"ARP", 4, 1, ARP_NAME}, {"ARP RATE", 3, 1, RATE_NAME}, {"ARP OCT", 2, 1, OCT_NAME},
};

static uint8_t *menu_ptr(int item) {
    switch (item) {
    case 0: return &patch.drive;
    case 1: return &patch.dist;
    case 2: return &patch.distdark;
    case 3: return &patch.destroy;
    case 4: return &patch.crush;
    case 5: return &patch.delay;
    case 6: return &patch.dtime;
    case 7: return &patch.dfeed;
    case 8: return &patch.dtone;
    case 9: return &patch.wobble;
    case 10: return &patch.chorus;
    case 11: return &patch.flange;
    case 12: return &patch.phaser;
    case 13: return &patch.tremolo;
    case 14: return &patch.shimmer;
    case 15: return &patch.limit;
    case 16: return &patch.noise;
    case 17: return &patch.pwm;
    case 18: return &patch.sync;
    case 19: return &patch.drift;
    case 20: return &patch.glide;
    case 21: return &patch.gate;
    case 22: return &patch.ring;
    case PATCH_ITEMS + 0: return &g_scale;
    case PATCH_ITEMS + 1: return &g_root;
    case PATCH_ITEMS + 2: return &g_chord;
    case PATCH_ITEMS + 3: return &g_arp;
    case PATCH_ITEMS + 4: return &g_arp_rate;
    default: return &g_arp_oct;
    }
}

static void menu_adjust(int clicks) {
    uint8_t *field = menu_ptr(menu_item);
    int was_arp = g_arp != 0;
    jt_irq_off();
    *field = (uint8_t)clamp(*field + MENU[menu_item].step * clicks, 0, MENU[menu_item].max);
    jt_irq_on();
    if (menu_item >= PATCH_ITEMS) setup_dirty = 1;
    if (menu_item == PATCH_ITEMS + 3) arp_mode_changed(was_arp);
}

/* ---- load report for the editor ----
 * Four times a second the synth sends F0 7D 03, the load, the voices, the shed flag, F7. It is a
 * message of its own, so the editor's state dump (F0 7D 02) is unchanged.
 *   load    the longest block of the last quarter second, in % of the time a block has, 0 to 127
 *           (a value over 100 means a block ran late)
 *   voices  voices sounding, 0 to 8
 *   shed    1 while the synth cuts releases short because the load is high */
static void load_report(uint32_t now) {
    static uint32_t last;
    if (now - last < 250) return;
    last = now;
    uint32_t peak = load_peak;
    load_peak = 0;
    uint32_t pct = peak / ((170000000u / JT_SAMPLE_RATE) * (uint32_t)JT_AUDIO_BLOCK / 100u);
    uint8_t active = 0;
    for (int i = 0; i < VOICES; i++) active = (uint8_t)(active + (voices[i].amp.stage != 0));
    const uint8_t m[7] = {0xF0, 0x7D, 0x03, (uint8_t)(pct > 127 ? 127 : pct), active, (uint8_t)(shed != 0), 0xF7};
    jt_midi_send_sysex(m, 7);
}

static void menu_show(void) {
    const menu_t *m = &MENU[menu_item];
    int v = *menu_ptr(menu_item);
    char num[5], pos[6];
    jt_oled_clear();
    jt_oled_text_big(0, 0, m->name, 2);
    if (m->labels) {
        jt_oled_text(0, 20, m->labels[v]);
    } else {
        int fill = v * 52 / 100;
        rect(0, 18, 55, 29, false);
        if (fill > 0) rect(2, 20, 1 + fill, 27, true);
        put3(num, v);
        jt_oled_text(60, 20, num);
    }
    pos[0] = (char)('0' + (menu_item + 1) / 10);
    pos[1] = (char)('0' + (menu_item + 1) % 10);
    pos[2] = '/';
    pos[3] = (char)('0' + MENU_ITEMS / 10);
    pos[4] = (char)('0' + MENU_ITEMS % 10);
    pos[5] = 0;
    jt_oled_text(88, 20, pos);
    jt_oled_flush();
}

static void select_turn(int clicks) {
    if (menu) {
        menu_adjust(clicks);
    } else if (seq_page) {
        jt_irq_off();
        for (int i = 0; i < (clicks < 0 ? -clicks : clicks); i++) {
            if (!step_active(selected_step)) pattern[selected_step] = 0;
            else pattern[selected_step] = (int8_t)clamp(pattern[selected_step] + (clicks < 0 ? -1 : 1), -12, 24);
        }
        jt_irq_on();
        setup_dirty = 1;
    } else {
        int p = (preset_index + clicks) % PRESETS;
        if (p < 0) p += PRESETS;
        load_preset(p);
    }
}

static void select_press_step(void) {
    jt_irq_off();
    pattern[selected_step] = step_active(selected_step) ? REST_STEP : 0;
    jt_irq_on();
    setup_dirty = 1;
}

/* ---- remote control from the editor in the browser (editor/, `just editor`) ----
 *
 * The editor talks plain USB MIDI. It sets values with control changes and the synth answers
 * with one SysEx dump whenever its state changes, from the editor or from the buttons, so the
 * page always shows what the synth does. Any MIDI channel works.
 *
 *   CC 20 to 53   the first 34 bytes of the patch in struct order (CORE_FIELDS then FX_FIELDS)
 *   CC 62 to 69   the other eight: the ADSR fields, the voice limit, the distortion and its tone
 *   CC 54 to 59   scale, root, chord, arp, arp rate, arp octaves
 *   CC 60         tempo minus 60 (0 to 120)
 *   CC 61         sequencer: 64 or more runs, below 64 stops
 *   CC 70 to 85   sequencer steps 1 to 16: 0 is a rest, else pitch plus 13 (1 to 37 = -12 to +24)
 *   CC 100        1 send a dump now, 2 save the tweaks of this preset, 3 forget them (factory),
 *                 4 save the playing settings and the sequence
 *
 * The dump is F0 7D 02, the preset number (0 to 111), the 42 patch bytes, the six playing
 * settings, tempo minus 60, the 16 steps as above, the sequencer state (0 or 1) and F7. */
#define RC_PATCH 20
#define RC_PATCH_BYTES 42
#define RC_PATCH_LOW 34         /* the first 34 fields sit at CC 20 to 53; the ADSR fields, the voice limit and the distortion follow at CC 62 to 69 */
#define RC_PATCH_HIGH 62
#define RC_SETUP 54
#define RC_TEMPO 60
#define RC_TRANSPORT 61
#define RC_STEP 70
#define RC_CMD 100
#define RC_DUMP (3 + 1 + RC_PATCH_BYTES + 6 + 1 + STEPS + 1 + 1)
_Static_assert(sizeof(patch_t) == RC_PATCH_BYTES, "the editor assumes a 42 byte patch");

static const uint8_t RC_PATCH_MAX[RC_PATCH_BYTES] = {
    WAVES - 1, 100, 100, 7, 100, 1, 100, 100, 100, 24, 1, 100, 100, 100, 100, 100, 100, 100,
    100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
    1, 100, 100, 100, 100, VOICES, 100, 100};
static const uint8_t RC_SETUP_MAX[6] = {8, 11, 11, 4, 3, 2};
static uint8_t rc_sent[RC_DUMP];
static uint32_t rc_dirty_since;
static int rc_force;

static void rc_build(uint8_t *m) {
    int n = 0;
    m[n++] = 0xF0;
    m[n++] = 0x7D;
    m[n++] = 0x02;
    m[n++] = (uint8_t)preset_index;
    for (int i = 0; i < RC_PATCH_BYTES; i++) m[n++] = ((const uint8_t *)&patch)[i];
    m[n++] = g_scale;
    m[n++] = g_root;
    m[n++] = g_chord;
    m[n++] = g_arp;
    m[n++] = g_arp_rate;
    m[n++] = g_arp_oct;
    m[n++] = (uint8_t)(bpm - 60);
    for (int i = 0; i < STEPS; i++) m[n++] = step_active(i) ? (uint8_t)(pattern[i] + 13) : 0;
    m[n++] = transport ? 1 : 0;
    m[n++] = 0xF7;
}

/* Returns 1 when the control change was one of the editor's. */
static int remote_cc(int cc, int v) {
    int field = cc >= RC_PATCH && cc < RC_PATCH + RC_PATCH_LOW ? cc - RC_PATCH :
        cc >= RC_PATCH_HIGH && cc < RC_PATCH_HIGH + (RC_PATCH_BYTES - RC_PATCH_LOW) ? RC_PATCH_LOW + cc - RC_PATCH_HIGH : -1;
    if (field >= 0) {
        int i = field;
        jt_irq_off();
        ((uint8_t *)&patch)[i] = (uint8_t)clamp(v, 0, RC_PATCH_MAX[i]);
        patch_changed();
        jt_irq_on();
    } else if (cc >= RC_SETUP && cc < RC_SETUP + 6) {
        static uint8_t *const field[6] = {&g_scale, &g_root, &g_chord, &g_arp, &g_arp_rate, &g_arp_oct};
        int i = cc - RC_SETUP, was_arp = g_arp != 0;
        jt_irq_off();
        *field[i] = (uint8_t)clamp(v, 0, RC_SETUP_MAX[i]);
        jt_irq_on();
        setup_dirty = 1;
        if (i == 3) arp_mode_changed(was_arp);
    } else if (cc == RC_TEMPO) {
        bpm = clamp(60 + v, 60, 180);
        tempo = (uint32_t)bpm;
        setup_dirty = 1;
    } else if (cc == RC_TRANSPORT) {
        jt_irq_off();
        if (v >= 64 && !transport) {
            transport = 1;
            start_pending = 1;
        } else if (v < 64 && transport) {
            transport = 0;
            stop_pending = 1;
        }
        jt_irq_on();
    } else if (cc >= RC_STEP && cc < RC_STEP + STEPS) {
        jt_irq_off();
        pattern[cc - RC_STEP] = v == 0 ? (int8_t)REST_STEP : (int8_t)clamp(v - 13, -12, 24);
        jt_irq_on();
        setup_dirty = 1;
    } else if (cc == RC_CMD) {
        if (v == 1) rc_force = 1;
        else if (v == 2) save_tweaks(preset_index);
        else if (v == 3) forget_tweaks(preset_index);
        else if (v == 4) setup_save_if_dirty();
    } else {
        return 0;
    }
    return 1;
}

/* Called every turn of the main loop: sends a dump 80 ms after the state last changed, so a
 * knob turned on the synth or a slider dragged in the editor makes one message and not fifty. */
static void rc_poll(uint32_t now) {
    uint8_t cur[RC_DUMP];
    rc_build(cur);
    int same = 1;
    for (int i = 0; i < RC_DUMP; i++)
        if (cur[i] != rc_sent[i]) same = 0;
    if (same && !rc_force) {
        rc_dirty_since = 0;
        return;
    }
    if (!rc_force) {
        if (!rc_dirty_since) rc_dirty_since = now | 1u;
        if (now - rc_dirty_since < 80) return;
    }
    jt_midi_send_sysex(cur, RC_DUMP);
    for (int i = 0; i < RC_DUMP; i++) rc_sent[i] = cur[i];
    rc_dirty_since = 0;
    rc_force = 0;
}

int main(void) {
    uint16_t last_keys = 0, stable_keys = 0, playing_keys = 0;
    uint8_t last_panel = 0, stable_panel = 0, seen_panel = 0, used = 0;
    int empty_keys = 0, warmup = 0, knob_raw[2] = {0, 0};
    int knob_value[2] = {650, 260}, knob_owned[2] = {0, 0};
    int32_t encoder_last, encoder_remainder = 0;
    uint8_t event[4], last_leds = 0xFF;
    uint32_t frame = 0, select_down_at = 0, settings_down_at = 0, arp_down_at = 0;
#if EXPANDED_DIAG
    uint32_t last_diag = 0;
#endif

#if EXPANDED_DIAG && !defined(JT_HOST)
    {   /* paint the unused stack so that the report can say how much of it was ever touched */
        volatile uint32_t *q = (volatile uint32_t *)&_ebss;
        volatile uint32_t *top = (volatile uint32_t *)((uintptr_t)__builtin_frame_address(0) - 256u);
        while (q < top) *q++ = 0xDEADBEEFu;
    }
#endif
    jt_init();
    jt_usb_init();
#ifndef JT_HOST
    /* The cycle counter that times every block (ARMv7-M Architecture Reference Manual, C1.8). */
    *(volatile uint32_t *)0xE000EDFCu |= 1u << 24;      /* DEMCR.TRCENA */
    *(volatile uint32_t *)0xE0001004u = 0;               /* DWT_CYCCNT */
    *(volatile uint32_t *)0xE0001000u |= 1u;             /* DWT_CTRL.CYCCNTENA */
    /* Flash prefetch on, which the core leaves off: about 5 % less time in the audio interrupt
     * (measured on the synth). The instruction and data caches are on already. */
    *(volatile uint32_t *)0x40022000u |= 1u << 8;
#endif
    for (int i = 0; i < STEPS; i++) pattern[i] = REST_STEP;
    setup_load();
    for (int i = 0; i < VOICES; i++) {
        float centered = (float)i - 3.5f;
        voices[i].owner = -1;
        voices[i].detune_mul = 1.0f + centered * 0.03f;
        voices[i].filter_offset = centered * 0.15f;
        voices[i].env_scale = centered * 0.012f;
        voices[i].osc[0].wave = JT_WAVE_SAW;
        voices[i].osc[1].wave = JT_WAVE_SAW;
        voices[i].osc[2].wave = JT_WAVE_TRIANGLE;
        voices[i].osc[0].phase = 0.17f * (float)i;
        voices[i].osc[1].phase = 0.17f * (float)i + 0.31f;
        voices[i].osc[2].phase = 0.11f * (float)i + 0.13f;
        for (int k = 0; k < 5; k++) {
            float ph = 0.23f * (float)i + 0.19f * (float)k;
            voices[i].xp[k] = ph - (float)(int)ph;
            voices[i].xi[k] = 0.0f;
        }
    }
    pitch_lfo.wave = JT_LFO_SINE;
    filter_lfo.wave = JT_LFO_SINE;
    shim_tape.buf = delay_line;
    shim_tape.mask = DELAY_LEN - 1;
    grains.size = 640.0f;                   /* 40 ms at 16 kHz */
    grains.pitch = 2.0f;                    /* an octave up */
    grains.spread = 400.0f;
    load_preset(0);

    for (int i = 0; i < 5; i++) {
        uint8_t panel = panel_read();
        uint16_t keys = jt_keyboard();
        last_panel = stable_panel = seen_panel = panel;
        last_keys = stable_keys = playing_keys = keys;
        knob_raw[0] = jt_pot(JT_ADC_CUTOFF);
        knob_raw[1] = jt_pot(JT_ADC_RESONANCE);
        jt_delay_ms(10);
    }
    used = stable_panel;            /* a button held at power-on does nothing when let go */
    encoder_last = jt_encoder();
    jt_audio_init(render);

    for (;;) {
        jt_delay_ms(10);
        uint32_t now = now_ms();

        load_report(now);
#if EXPANDED_DIAG
        if (now - last_diag >= 500) {
            last_diag = now;
            uint32_t peak = load_peak / 100u, last = load_last / 100u;
            load_peak = 0;
#ifdef JT_HOST
            uint32_t acr = 0;               /* no flash controller on a computer */
#else
            uint32_t acr = *(volatile uint32_t *)0x40022000u;
#endif
            uint8_t active = 0;
            for (int i = 0; i < VOICES; i++) active = (uint8_t)(active + (voices[i].amp.stage != 0));
            uint32_t sec[4];
            for (int k = 0; k < 4; k++) { sec[k] = sec_max[k] / 100u; sec_max[k] = 0; }
            uint32_t sfree = stack_free() / 16u;
            uint8_t m[26] = {0xF0, 0x7D, 0x01, (uint8_t)((peak >> 7) & 0x7F), (uint8_t)(peak & 0x7F),
                             (uint8_t)((last >> 7) & 0x7F), (uint8_t)(last & 0x7F), active, shed,
                             (uint8_t)(preset_index & 0x7F), (uint8_t)((acr >> 28) & 0x7F),
                             (uint8_t)((acr >> 21) & 0x7F), (uint8_t)((acr >> 14) & 0x7F),
                             (uint8_t)((acr >> 7) & 0x7F), (uint8_t)(acr & 0x7F),
                             (uint8_t)((sec[0] >> 7) & 0x7F), (uint8_t)(sec[0] & 0x7F),
                             (uint8_t)((sec[1] >> 7) & 0x7F), (uint8_t)(sec[1] & 0x7F),
                             (uint8_t)((sec[2] >> 7) & 0x7F), (uint8_t)(sec[2] & 0x7F),
                             (uint8_t)((sec[3] >> 7) & 0x7F), (uint8_t)(sec[3] & 0x7F),
                             (uint8_t)((sfree >> 7) & 0x7F), (uint8_t)(sfree & 0x7F), 0xF7};
            jt_midi_send_sysex(m, 26);
        }
#endif

        while (midi_tail != midi_head) {
            jt_midi_send(midi_q[midi_tail][0], midi_q[midi_tail][1], midi_q[midi_tail][2]);
            midi_tail = (uint8_t)((midi_tail + 1) & 15);
        }
        rc_poll(now);

        uint8_t raw_panel = panel_read();
        if (raw_panel == last_panel) stable_panel = raw_panel;
        last_panel = raw_panel;
        uint8_t pressed = stable_panel & (uint8_t)~seen_panel;
        uint8_t released = seen_panel & (uint8_t)~stable_panel;
        seen_panel = stable_panel;

        uint16_t raw_keys = jt_keyboard();
        if (raw_keys && raw_keys == last_keys) {
            stable_keys = raw_keys;
            empty_keys = 0;
        } else if (!raw_keys && ++empty_keys >= 3) {
            stable_keys = 0;
        }
        last_keys = raw_keys;

        if (warmup < 2) {
            warmup++;
            playing_keys = stable_keys;
            continue;
        }

        used &= (uint8_t)~pressed;
        if (pressed & BTN_SELECT) {
            select_down_at = now;
            if (seq_page && !menu) select_press_step();
        }
        if (pressed & BTN_SETTINGS) settings_down_at = now;
        if (pressed & BTN_ARP) arp_down_at = now;

        /* SELECT turns: a held function button takes them, else preset or step pitch. */
        int32_t enc = jt_encoder();
        encoder_remainder += enc - encoder_last;
        encoder_last = enc;
        int clicks = encoder_remainder / 8;
        encoder_remainder -= clicks * 8;
        if (clicks) {
            int active = -1;
            for (int b = 0; b < 6 && active < 0; b++)
                if (stable_panel & (1u << b)) active = b;
            if (active >= 0) {
                adjust(active, clicks);
                used |= (uint8_t)(1u << active);
            } else {
                if (stable_panel & BTN_SELECT) used |= BTN_SELECT;
                select_turn(clicks);
            }
        }

        /* Touch keys. */
        uint16_t down = stable_keys & (uint16_t)~playing_keys;
        uint16_t up = playing_keys & (uint16_t)~stable_keys;
        int gesture_start = playing_keys == 0;
        for (int k = 0; k < JT_KEYBOARD_KEYS; k++) {
            uint16_t bit = JT_KEYBOARD_BIT(k);
            if (down & bit) {
                if (stable_panel & BTN_SETTINGS) {
                    load_preset(preset_index / BANK * BANK + k);
                    used |= BTN_SETTINGS;
                } else if (seq_page) {
                    selected_step = k;
                } else {
                    if (gesture_start && latched_keys) release_latched();
                    latched_keys &= (uint16_t)~bit;
                    sounding_keys |= bit;
                    key_on(k);
                }
            }
            if ((up & bit) && (sounding_keys & bit)) {
                sounding_keys &= (uint16_t)~bit;
                if (latch) {
                    latched_keys |= bit;
                } else {
                    key_off(k);
                }
            }
        }
        playing_keys = stable_keys;
        arp_mask = (uint16_t)(sounding_keys | latched_keys);
        arp_refresh();

        /* Buttons act when let go, so a hold can still turn into a tweak. */
        for (int b = 0; b < 6; b++) {
            uint8_t bit = (uint8_t)(1u << b);
            if ((released & bit) && !(used & bit)) {
                /* SETTINGS held about half a second without turning or touching opens the menu. */
                if (b == 5 && now - settings_down_at >= 600) {
                    menu = !menu;
                } else if (b == 4 && !seq_page && !menu && now - arp_down_at >= 600) {
                    latch = !latch;             /* ARP held about half a second without turning: latch */
                    if (!latch) release_latched();
                    view("LATCH", latch ? "ON" : "OFF", -1, "", 1000);
                } else {
                    tap(b);
                }
            }
        }
        if ((released & BTN_SELECT) && !(used & BTN_SELECT) && menu) {
            /* a tap goes to the next item, holding it for half a second goes back */
            menu_item = (menu_item + (now - select_down_at >= 500 ? MENU_ITEMS - 1 : 1)) % MENU_ITEMS;
        } else if ((released & BTN_SELECT) && !(used & BTN_SELECT) && !seq_page) {
            uint32_t held = now - select_down_at;
            if (held < 1000) {
                load_preset(preset_index);
                view("RESET", "", -1, "", 800);
            } else if (held < 3000) {
                save_tweaks(preset_index);
            } else {
                forget_tweaks(preset_index);
            }
        }

        while (midi_pop(event)) {
            int kind = event[0] & 0x0F;
            int note = event[2];
            int owner = 32 + note;
            const uint32_t bit = 1u << (note & 31);
            uint32_t *down = &midi_down[(note >> 5) & 3], *held = &midi_latched[(note >> 5) & 3];
            if (kind == 9 && event[3]) {
                if (g_arp && latch && !sounding_keys && !(midi_down[0] | midi_down[1] | midi_down[2] | midi_down[3]))
                    release_latched();          /* the first note of a new phrase lets the latched one go */
                *down |= bit;
                *held &= ~bit;
                if (g_arp) {
                    arp_refresh();              /* the arpeggiator plays it */
                } else {
                    jt_irq_off();
                    note_on(note, event[3], owner);
                    jt_irq_on();
                }
            } else if (kind == 8 || kind == 9) {
                if (g_arp && latch && (*down & bit)) *held |= bit;      /* latch keeps it in the arpeggio */
                *down &= ~bit;
                if (g_arp) {
                    arp_refresh();
                } else {
                    jt_irq_off();
                    note_off(owner);
                    jt_irq_on();
                }
            } else if (kind == 0xB && event[2] == 1) {
                mod_wheel = event[3];
            } else if (kind == 0xB && remote_cc(event[2], event[3])) {
                /* the editor's controls: see "remote control" above */
            } else if (kind == 0xC) {
                if (event[2] < PRESETS) load_preset(event[2]);
            } else if (kind == 0xD) {
                channel_pressure = event[2];
            } else if (kind == 0xA) {
                jt_irq_off();
                for (int i = 0; i < VOICES; i++)
                    if (voices[i].owner == owner)
                        voices[i].pressure = (float)event[3] * (1.0f / 127.0f);
                jt_irq_on();
            }
        }

        for (int i = 0; i < 2; i++) {
            int raw = jt_pot(i == 0 ? JT_ADC_CUTOFF : JT_ADC_RESONANCE);
            if (!knob_owned[i]) {
                int delta = raw - knob_raw[i];
                if (delta > 90 || delta < -90) knob_owned[i] = 1;
            }
            knob_raw[i] = raw;
            if (knob_owned[i]) knob_value[i] = raw * 1000 / 4095;
        }

        int cutoff = knob_value[0];
        int resonance = knob_value[1];
        jt_irq_off();
        cutoff_control = (uint32_t)cutoff;
        resonance_control = (uint32_t)resonance;
        jt_irq_on();
        if (patch.fenv_on) cutoff += (int)(filter_envelope * (float)patch.fenv_amt * 2.0f);
        cutoff += (int)(mod_wheel * 100u / 127u);
        cutoff += (int)(channel_pressure * 60u / 127u);
        cutoff = clamp(cutoff, 0, 1000);
        jt_filter((uint16_t)cutoff, (uint16_t)resonance);

        /* A button's light shows that its function is on, or that the button is held. */
        uint8_t leds = stable_panel & BTN_FUNCTIONS;
        if (patch.motion_on) leds |= JT_LED_LFO;
        if (patch.fenv_on) leds |= JT_LED_FILTER;
        if (seq_page ? (int)transport : (g_arp || latch)) leds |= JT_LED_ARP;
        if (seq_page || menu) leds |= JT_LED_SETTINGS;
        if (leds != last_leds) {
            jt_leds(leds);
            last_leds = leds;
        }

        if (++frame >= 4) {
            frame = 0;
            uint16_t lit = (uint16_t)(stable_keys | latched_keys);
            uint32_t held = now - select_down_at;
            if ((stable_panel & BTN_SELECT) && !(used & BTN_SELECT) && !seq_page && !menu && held > 300) {
                /* what letting go now would do: reset under 1 s, save to 3 s, then factory */
                view_text(held < 1000 ? "RESET" : held < 3000 ? "SAVE" : "FACTORY", "",
                          (int)(held * 100 / 3000), "");
                draw_view();
            } else if (view_until > now) {
                draw_view();
            } else if (menu) {
                menu_show();
            } else if (seq_page) {
                draw_seq(selected_step, bpm, preset_index);
            } else {
                draw_play(preset_index, octave, latch, lit);
            }
        }
    }
}

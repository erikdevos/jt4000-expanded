/* Cinema: an eight-voice polyphonic performance synth with filmic presets, played like a piano.
 *
 * Every function has two layers. A tap switches or cycles; holding the button and turning
 * SELECT sets how much. The display shows the value while you turn.
 *
 *   touch keys       play (PLAY page); choose a step (SEQ page)
 *   SELECT turn      previous / next preset (PLAY); pitch of the step (SEQ)
 *   SELECT press     tweaks back to the preset (PLAY); step on/off (SEQ)
 *   SELECT hold      under 1 s reset, 1 to 3 s save the tweaks for this preset, over 3 s factory
 *   OSC              tap: saw / square / triangle.   hold + turn: detune
 *   LFO              tap: motion on/off.             hold + turn: motion amount
 *   FILTER           tap: filter envelope on/off.    hold + turn: filter envelope amount
 *   AMP              tap: PAD LEAD PLUCK SWELL HIT.  hold + turn: envelope time
 *   ARP              tap: latch (PLAY) or run/stop (SEQ).  hold + turn: reverb (PLAY) or tempo (SEQ)
 *   SETTINGS         tap: PLAY / SEQ page.           hold + turn: octave.  hold + key: preset in this bank of 16
 *                    hold 0.6 s alone: the menu (DRIVE DESTROY DELAY DLY TIME DLY FEED). Tap closes it. In it, SELECT turn sets the value, SELECT press the next item
 *   cutoff/resonance the analog filter, and the voice filters
 *   USB MIDI         notes, velocity, program change (preset), CC1 mod wheel, aftertouch
 *
 * The sequencer is empty and stopped at power-on. It plays with the current preset.
 */
#include "jt4000.h"
#include "jt_dsp.h"

#define SR ((float)JT_SAMPLE_RATE)
#define VOICES 8
#define STEPS 16
#define SEQ_OWNER 1000
#define REST_STEP (-128)
#define PRESETS 48              /* three banks of 16: SETTINGS + a key picks within the bank */
#define BANK 16
#define SAVE_TAG JT_TAG('C', 'N', '0', '4')
#define SAVE_STRIDE 32          /* bytes of EEPROM per preset: 18 of patch + 8 of record header */

enum { WAVE_SAW, WAVE_SQUARE, WAVE_TRIANGLE, WAVES };
enum { ENV_PAD, ENV_LEAD, ENV_PLUCK, ENV_SWELL, ENV_HIT, ENV_ORGAN, ENV_STAB, ENV_BOW, ENVS };

/* What a preset sets and the controls then change. One byte each.
 *
 * The Prophet-600 that the Pro 800 copies has two oscillators a voice, a resonant low-pass
 * filter with its own envelope, and "poly-mod": that envelope also bends the pitch of
 * oscillator A. The last four fields reach for that: oscillator B at an interval (a fifth or
 * an octave up is what makes a pad sound open), a filter envelope that decays by itself
 * (percussive bass and pizzicato), and the pitch bend that rides on it (zaps, bells,
 * brass scoops). */
typedef struct {
    uint8_t wave, detune, sub, env, time;
    uint8_t fenv_on, fenv_amt;      /* filter envelope, how far it opens */
    uint8_t fdec;                   /* 0: the filter follows the amplitude; else it decays alone, 1 fast to 100 slow */
    uint8_t pmod;                   /* poly-mod: pitch of oscillator A rides the decay. 50 none, over 50 starts sharp, under 50 starts flat. Needs fdec. */
    uint8_t interval;               /* oscillator B in semitones above A, plus 12: 12 unison, 19 a fifth, 24 an octave */
    uint8_t motion_on, motion;      /* vibrato and the slow filter breath */
    uint8_t rev;                    /* reverb amount and length */
    uint8_t drive;                  /* overdrive on every voice after its filter, 0 clean to 100 raw */
    uint8_t destroy;                /* fold-back and hard clipping on every voice after its filter, 0 off to 100 wrecked */
    uint8_t delay;                  /* echo level, 0 off */
    uint8_t dtime;                  /* echo time, 60 ms to 250 ms */
    uint8_t dfeed;                  /* echo feedback, 0 one repeat to 100 long */
} patch_t;

typedef struct {
    const char *name;               /* at most 8 characters: it is drawn 16 pixels high */
    patch_t patch;
    int8_t bright;                  /* shifts the voice filters, in semitones of cutoff */
} preset_t;

/* Families, in order: PAD 1-6, STR 7-11, BRS 12-16, KEY 17-20, BAS 21-24, LED 25-27, FX 28-32, DRM 33-48.
 * Written from what defines the Pro 800 and without hearing them on the synth: judge by ear. */
static const preset_t PRESET[PRESETS] = {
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
};

static const char *family(int preset) {
    return preset < 6 ? "PAD" : preset < 11 ? "STR" : preset < 16 ? "BRS" : preset < 20 ? "KEY" :
        preset < 24 ? "BAS" : preset < 27 ? "LED" : preset < 32 ? "FX " : "DRM";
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
    float detune_mul, filter_offset, env_scale;
    uint32_t age, held_samples;
    int16_t owner;
} voice_t;

static voice_t voices[VOICES];
static jt_lfo_t pitch_lfo;
static jt_lfo_t filter_lfo;
static jt_reverb_t reverb;
#define DELAY_LEN 4096          /* 16 kHz: 256 ms in 8 KiB */
static int16_t delay_line[DELAY_LEN];

static patch_t patch;                       /* what is playing: a preset plus tweaks */
static patch_t saved[PRESETS];              /* tweaks kept in the EEPROM, per preset */
static uint8_t has_saved[PRESETS];
static volatile int32_t bright_offset;
static volatile float rev_mix = 0.55f;
static volatile uint32_t audio_samples;     /* the clock: every timeout counts these */

static volatile int8_t pattern[STEPS];
static volatile uint32_t tempo = 86;
static volatile uint32_t transport;
static volatile uint32_t start_pending;
static volatile uint32_t stop_pending;
static volatile int32_t sequence_midi_note = -1;
static volatile uint32_t playing_step;
static volatile float filter_envelope;
static volatile uint32_t cutoff_control = 650;
static volatile uint32_t resonance_control = 260;
static volatile uint32_t mod_wheel;
static volatile uint32_t channel_pressure;
static uint32_t voice_age;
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

static void set_envelopes(void) {
    float time = jt_exp2(((float)patch.time - 50.0f) * 0.04f);      /* 0.25 to 4 times */
    for (int i = 0; i < VOICES; i++) {
        float scale = voices[i].env_scale;
        jt_env_set(&voices[i].amp, SR, ENV[patch.env].attack * time * (1.0f + scale),
                   ENV[patch.env].decay * (1.0f + 0.5f * scale), ENV[patch.env].sustain,
                   ENV[patch.env].release * time * (1.0f + 1.6f * scale));
    }
}

static void set_waves(void) {
    int wave = patch.wave == WAVE_SAW ? JT_WAVE_SAW :
        patch.wave == WAVE_SQUARE ? JT_WAVE_SQUARE : JT_WAVE_TRIANGLE;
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

static int allocate_voice(int owner) {
    for (int i = 0; i < VOICES; i++)
        if (voices[i].owner == owner) return i;
    for (int offset = 0; offset < VOICES; offset++) {
        int i = (int)((voice_cursor + (uint32_t)offset) & (VOICES - 1));
        if (voices[i].amp.stage == 0) return i;
    }
    int best = -1;
    float quietest = 1e9f;
    for (int i = 0; i < VOICES; i++) {
        if (voices[i].owner < 0 && voices[i].amp.level < quietest) {
            quietest = voices[i].amp.level;
            best = i;
        }
    }
    if (best >= 0) return best;
    uint32_t oldest = UINT32_MAX;
    for (int i = 0; i < VOICES; i++) {
        if (voices[i].age < oldest) {
            oldest = voices[i].age;
            best = i;
        }
    }
    return best;
}

static void note_on(int note, int velocity, int owner) {
    int best = allocate_voice(owner);
    if (note < 0) note = 0;
    if (note > 127) note = 127;
    voice_t *v = &voices[best];
    int glide = v->owner >= 0 && v->amp.stage != 0;
    v->target = (float)note;
    if (glide) v->glide = 0.12f;
    else {
        v->note = v->target;
        v->glide = 1.0f;
    }
    v->velocity = (float)velocity * (1.0f / 127.0f);
    v->pressure = 0.0f;
    v->owner = (int16_t)owner;
    v->age = ++voice_age;
    v->held_samples = 0;
    voice_cursor = ((uint32_t)best + 1u) & (VOICES - 1);
    v->filter.s1 = 0.0f;
    v->filter.s2 = 0.0f;
    jt_env_gate(&v->amp, true);
}

static void note_off(int owner) {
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

static void render(int16_t *out, int n) {
    static uint32_t sample_in_step, step_index = STEPS - 1;
    static uint32_t sequence_note_active;
    static uint32_t reverb_phase;
    static float reverb_now, reverb_prev, half_sample, half_dry;
    static uint32_t delay_pos;
    static float delay_out;

    audio_samples += (uint32_t)n;
    uint32_t step_samples = (uint32_t)(JT_SAMPLE_RATE * 15u) / tempo;
    if (step_samples < 1) step_samples = 1;

    float detune = (float)patch.detune * 0.000076f;
    float sub_gain = (float)patch.sub * 0.0032f;
    float motion = patch.motion_on ? (float)patch.motion * 0.01f : 0.0f;
    float filter_env = patch.fenv_on ? (float)patch.fenv_amt * 0.4f : 0.0f;
    float mix_rev = rev_mix;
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
        float pitch = voice->note + vibrato;
        float spread = detune * voice->detune_mul;
        jt_osc_hz(&voice->osc[0], jt_note_hz(pitch + bend) * (1.0f - spread), SR);
        jt_osc_hz(&voice->osc[1], jt_note_hz(pitch + interval) * (1.0f + spread), SR);
        jt_osc_hz(&voice->osc[2], jt_note_hz(pitch) * 0.5f, SR);
        float env = shape * filter_env;
        float velocity_open = (voice->velocity - 0.5f) * 18.0f;
        float key_track = (voice->note - 60.0f) * 0.45f;
        float wheel_open = mod * 22.0f + pressure * 10.0f;
        float cutoff = base_cut + key_track + velocity_open + voice->filter_offset +
            breath + env + wheel_open;
        jt_svf_set(&voice->filter, jt_note_hz(cutoff), resonance, SR);
    }

    for (int i = 0; i < n; i++) {
        if (stop_pending) {
            sequence_note_off();
            sequence_note_active = 0;
            stop_pending = 0;
        }
        if (start_pending) {
            sequence_note_off();
            sample_in_step = 0;
            start_pending = 0;
            step_index = 0;
            playing_step = step_index;
            start_step((int)step_index);
            sequence_note_active = (uint32_t)step_active((int)step_index);
        } else if (transport && ++sample_in_step >= step_samples) {
            sample_in_step -= step_samples;
            step_index = (step_index + 1) & (STEPS - 1);
            playing_step = step_index;
            start_step((int)step_index);
            sequence_note_active = (uint32_t)step_active((int)step_index);
        }

        uint32_t gate_samples = step_samples * 72u / 100u;
        if (sequence_note_active && sample_in_step >= gate_samples) {
            sequence_note_off();
            sequence_note_active = 0;
        }

        float mix = 0.0f;
        for (int v = 0; v < VOICES; v++) {
            voice_t *voice = &voices[v];
            float env = jt_env_next(&voice->amp);
            if (env > peak_env) peak_env = env;
            if (voice->owner >= 0) voice->held_samples++;
            if (voice->amp.stage == 0) continue;

            float a = jt_osc_next(&voice->osc[0]);
            float b = jt_osc_next(&voice->osc[1]);
            float sub = jt_osc_next(&voice->osc[2]);
            float wave = jt_softclip((a + b) * 0.62f + sub * sub_gain);
            float level = 0.16f + 0.84f * voice->velocity * voice->velocity;
            float filtered = jt_svf_next(&voice->filter, wave);
            /* Drive and destroy come after the voice filter. Before it, the cutoff took the new
             * harmonics away again and the effect was barely audible. The knob's analog filter
             * still follows, so the cutoff knob tames the buzz. */
            if (patch.drive || patch.destroy) {
                float x = filtered * 2.0f;
                if (patch.drive)
                    x = (jt_softclip(x * drive_in + drive_bias) - drive_dc) * drive_out;
                if (patch.destroy) {
                    /* A wavefolder: a triangle of period 4 that folds the signal back each
                     * time it passes +-1, so a lot of gain makes many folds and harmonics
                     * that are not harmonic. A hard clip on top makes it squarer. */
                    float t = x * destroy_in * 0.25f + 64.25f;
                    float f = t - (float)(int)t;
                    x = (f < 0.5f ? f * 4.0f - 1.0f : 3.0f - f * 4.0f) * 1.6f;
                    if (x > 1.0f) x = 1.0f;
                    else if (x < -1.0f) x = -1.0f;
                    x *= destroy_out;
                }
                filtered = x * 0.8f;
            }
            mix += filtered * env * level;
        }

        float dry = mix * 0.24f;
        float wet = dry + delay_out * delay_mix;
        if (reverb_phase == 0) {
            half_sample = wet;
            half_dry = dry;
            out[i] = (int16_t)(jt_softclip(wet + reverb_prev * mix_rev) * 30000.0f);
            reverb_phase = 1;
        } else {
            /* Echo and reverb both run at 16 kHz. The echo is fed back through the clipper
             * so that it saturates instead of running away, and the reverb hears it too. */
            float input = 0.5f * (half_sample + wet);
            uint32_t read = delay_pos + DELAY_LEN - delay_samples;
            if (read >= DELAY_LEN) read -= DELAY_LEN;
            delay_out = (float)delay_line[read] * (1.0f / 32768.0f);
            delay_line[delay_pos] = (int16_t)(jt_softclip(0.5f * (half_dry + dry) + delay_out * delay_feed) * 32000.0f);
            if (++delay_pos >= DELAY_LEN) delay_pos = 0;
            reverb_prev = reverb_now;
            reverb_now = jt_reverb_next(&reverb, input);
            out[i] = (int16_t)(jt_softclip(wet + reverb_prev * mix_rev) * 30000.0f);
            reverb_phase = 0;
        }
    }
    filter_envelope = decay_rate > 0.0f ? peak_fe : peak_env;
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
    return a->wave != b->wave || a->detune != b->detune || a->sub != b->sub ||
        a->env != b->env || a->time != b->time || a->fenv_on != b->fenv_on ||
        a->fenv_amt != b->fenv_amt || a->fdec != b->fdec || a->pmod != b->pmod ||
        a->interval != b->interval || a->motion_on != b->motion_on ||
        a->motion != b->motion || a->rev != b->rev || a->drive != b->drive ||
        a->destroy != b->destroy || a->delay != b->delay || a->dtime != b->dtime || a->dfeed != b->dfeed;
}

static const patch_t *base_patch(int preset, int use_saved) {
    return use_saved && has_saved[preset] ? &saved[preset] : &PRESET[preset].patch;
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
    row[0] = (char)('0' + (preset + 1) / 10);
    row[1] = (char)('0' + (preset + 1) % 10);
    if (patch_differs(&patch, base_patch(preset, 1))) row[2] = '*';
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
    jt_oled_clear();
    jt_oled_text_big(0, 0, PRESET[preset].name, 2);
    jt_oled_text(0, 16, row);
    draw_piano(lit);
    jt_oled_flush();
}

static void draw_seq(int selected, int bpm, int preset) {
    char line[17];
    char *d = put(line, transport ? "SEQ RUN " : "SEQ STOP ");
    d = put3(d, bpm);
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
    put(d, PRESET[preset].name);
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
static uint8_t checked[PRESETS];    /* saved tweaks are read the first time a preset is chosen */

static int patch_valid(const patch_t *p) {
    return p->wave < WAVES && p->env < ENVS && p->detune <= 100 && p->sub <= 100 &&
        p->time <= 100 && p->fenv_amt <= 100 && p->fdec <= 100 && p->pmod <= 100 &&
        p->interval <= 24 && p->motion <= 100 && p->rev <= 100 && p->drive <= 100 && p->destroy <= 100 &&
        p->delay <= 100 && p->dtime <= 100 && p->dfeed <= 100 &&
        p->fenv_on <= 1 && p->motion_on <= 1;
}

static void load_preset(int preset) {
    if (!checked[preset]) {
        patch_t p;
        checked[preset] = 1;
        if (jt_store_load((uint16_t)(preset * SAVE_STRIDE), SAVE_TAG, &p, (int)sizeof p) && patch_valid(&p)) {
            saved[preset] = p;
            has_saved[preset] = 1;
        }
    }
    preset_index = preset;
    jt_irq_off();
    bright_offset = PRESET[preset].bright;
    patch = *base_patch(preset, 1);
    patch_changed();
    jt_irq_on();
}

static void save_tweaks(int preset) {
    saved[preset] = patch;
    has_saved[preset] = 1;
    if (jt_store_save((uint16_t)(preset * SAVE_STRIDE), SAVE_TAG, &saved[preset], (int)sizeof patch))
        view("SAVED", "", -1, "", 1000);
    else
        view("SAVE ERR", "", -1, "", 1500);
}

static void forget_tweaks(int preset) {
    static const uint8_t blank[sizeof(patch_t) + 8];
    has_saved[preset] = 0;
    jt_store_write((uint16_t)(preset * SAVE_STRIDE), blank, (int)sizeof blank);
    load_preset(preset);
    view("FACTORY", "", -1, "", 1000);
}

/* ---- performance state ---- */

static int octave;
static int latch;
static int seq_page;
static int menu;                    /* the global menu is open */
static int menu_item;
#define MENU_ITEMS 5
static int selected_step;
static int bpm = 86;
static uint16_t latched_keys;       /* keys let go while latch was on: still sounding */
static uint16_t sounding_keys;      /* keys down that started a note */
static int key_note[JT_KEYBOARD_KEYS];

static void release_latched(void) {
    for (int k = 0; k < JT_KEYBOARD_KEYS; k++) {
        uint16_t bit = JT_KEYBOARD_BIT(k);
        if (latched_keys & bit) {
            jt_irq_off();
            note_off(k + 1);
            jt_irq_on();
            jt_midi_send(0x80, (uint8_t)key_note[k], 0);
        }
    }
    latched_keys = 0;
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
        view(patch.wave == WAVE_SAW ? "SAW" : patch.wave == WAVE_SQUARE ? "SQUARE" : "TRIANGLE",
             "OSC WAVE", -1, "", 1000);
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
            latch = !latch;
            if (!latch) release_latched();
            view("LATCH", latch ? "ON" : "OFF", -1, "", 1000);
        }
        break;
    default:
        if (menu) {
            menu = 0;
            view("MENU", "CLOSED", -1, "", 600);
            break;
        }
        seq_page = !seq_page;
        view(seq_page ? "SEQUENCE" : "PLAY", "PAGE", -1, "", 800);
        break;
    }
}

/* The global menu: settings that are not worth a button of their own. Each item edits the
 * playing patch, so SELECT held 1 to 3 s saves it with the preset like the other tweaks. */
static uint8_t *menu_field(int item) {
    switch (item) {
    case 0: return &patch.drive;
    case 1: return &patch.destroy;
    case 2: return &patch.delay;
    case 3: return &patch.dtime;
    default: return &patch.dfeed;
    }
}

static const char *const MENU_NAME[MENU_ITEMS] = {"DRIVE", "DESTROY", "DELAY", "DLY TIME", "DLY FEED"};

static void menu_adjust(int clicks) {
    uint8_t *field = menu_field(menu_item);
    jt_irq_off();
    *field = (uint8_t)clamp(*field + 2 * clicks, 0, 100);
    jt_irq_on();
}

static void menu_show(void) {
    char num[5];
    put3(num, *menu_field(menu_item));
    view_text(MENU_NAME[menu_item], "", *menu_field(menu_item), num);
    draw_view();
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
}

int main(void) {
    uint16_t last_keys = 0, stable_keys = 0, playing_keys = 0;
    uint8_t last_panel = 0, stable_panel = 0, seen_panel = 0, used = 0;
    int empty_keys = 0, warmup = 0, knob_raw[2] = {0, 0};
    int knob_value[2] = {650, 260}, knob_owned[2] = {0, 0};
    int32_t encoder_last, encoder_remainder = 0;
    uint8_t event[4], last_leds = 0xFF;
    uint32_t frame = 0, select_down_at = 0, settings_down_at = 0;

    jt_init();
    jt_usb_init();
    for (int i = 0; i < STEPS; i++) pattern[i] = REST_STEP;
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
    }
    pitch_lfo.wave = JT_LFO_SINE;
    filter_lfo.wave = JT_LFO_SINE;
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

        while (midi_tail != midi_head) {
            jt_midi_send(midi_q[midi_tail][0], midi_q[midi_tail][1], midi_q[midi_tail][2]);
            midi_tail = (uint8_t)((midi_tail + 1) & 15);
        }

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
                    int note = clamp(47 + k + 12 * octave, 0, 127);
                    key_note[k] = note;
                    latched_keys &= (uint16_t)~bit;
                    sounding_keys |= bit;
                    jt_irq_off();
                    note_on(note, 100, k + 1);
                    jt_irq_on();
                    jt_midi_send(0x90, (uint8_t)note, 100);
                }
            }
            if ((up & bit) && (sounding_keys & bit)) {
                sounding_keys &= (uint16_t)~bit;
                if (latch) {
                    latched_keys |= bit;
                } else {
                    jt_irq_off();
                    note_off(k + 1);
                    jt_irq_on();
                    jt_midi_send(0x80, (uint8_t)key_note[k], 0);
                }
            }
        }
        playing_keys = stable_keys;

        /* Buttons act when let go, so a hold can still turn into a tweak. */
        for (int b = 0; b < 6; b++) {
            uint8_t bit = (uint8_t)(1u << b);
            if ((released & bit) && !(used & bit)) {
                /* SETTINGS held about half a second without turning or touching opens the menu. */
                if (b == 5 && now - settings_down_at >= 600) menu = !menu;
                else tap(b);
            }
        }
        if ((released & BTN_SELECT) && !(used & BTN_SELECT) && menu) {
            menu_item = (menu_item + 1) % MENU_ITEMS;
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

        while (jt_midi_get(event)) {
            int kind = event[0] & 0x0F;
            int note = event[2];
            int owner = 32 + note;
            if (kind == 9 && event[3]) {
                jt_irq_off();
                note_on(note, event[3], owner);
                jt_irq_on();
            } else if (kind == 8 || kind == 9) {
                jt_irq_off();
                note_off(owner);
                jt_irq_on();
            } else if (kind == 0xB && event[2] == 1) {
                mod_wheel = event[3];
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
        if (seq_page ? (int)transport : latch) leds |= JT_LED_ARP;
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

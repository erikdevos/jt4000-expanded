/* Cinema: an eight-voice polysynth and a 16-step note sequencer.
 *
 *   OSC button       cycle saw, square and triangle
 *   LFO button       toggle delayed-onset vibrato
 *   FILTER button    toggle the filter envelope
 *   AMP button       cycle PAD, LEAD and PLUCK envelopes
 *   ARP button       toggle sequencer root-follow from the last played key
 *   SETTINGS button  switch between PLAY and EDIT
 *   touch keys       play notes in PLAY; choose a step in EDIT
 *   SELECT turn      tempo in PLAY; selected-step pitch in EDIT
 *   SELECT press     start/stop in PLAY; toggle the selected step in EDIT
 *   cutoff/resonance the analog filter, and the voice filters
 *   USB MIDI         notes, velocity, CC1 mod wheel and channel/poly aftertouch
 */
#include "jt4000.h"
#include "jt_dsp.h"

#define SR ((float)JT_SAMPLE_RATE)
#define VOICES 8
#define STEPS 16
#define SEQ_OWNER 1000
#define REST_STEP (-128)

enum { WAVE_SAW, WAVE_SQUARE, WAVE_TRIANGLE };
enum { ENV_PAD, ENV_LEAD, ENV_PLUCK };

typedef struct {
    jt_osc_t osc[3];
    jt_env_t amp;
    jt_svf_t filter;
    float note, target, velocity, glide, pressure;
    float detune, filter_offset, env_scale;
    uint32_t age, held_samples;
    int16_t owner;
} voice_t;

static voice_t voices[VOICES];
static jt_lfo_t pitch_lfo;
static jt_lfo_t filter_lfo;
static jt_reverb_t reverb;
static volatile int8_t pattern[STEPS] = {
    0, 7, 12, REST_STEP, 10, 7, 3, REST_STEP,
    5, 7, 12, 15, 12, REST_STEP, 7, 3
};
static volatile uint32_t tempo = 86;
static volatile uint32_t transport = 1;
static volatile uint32_t start_pending;
static volatile uint32_t stop_pending;
static volatile int32_t transpose;
static volatile uint32_t root_follow;
static volatile uint32_t pitch_drift = 1;
static volatile uint32_t filter_env_on = 1;
static volatile uint32_t edit_mode;
static volatile uint32_t wave_mode;
static volatile uint32_t env_mode = ENV_LEAD;
static volatile float filter_envelope;
static volatile uint32_t cutoff_control = 650;
static volatile uint32_t resonance_control = 260;
static volatile int32_t sequence_midi_note = -1;
static volatile int32_t last_key_note = 60;
static volatile uint32_t playing_step;
static volatile uint32_t mod_wheel;
static volatile uint32_t channel_pressure;
static uint32_t voice_age;
static uint32_t voice_cursor;
static int selected_step;

static const char *const WAVE_NAMES[] = {"SAW", "SQR", "TRI"};
static const char *const ENV_NAMES[] = {"PAD", "LEAD", "PLUCK"};

static void set_envelopes(void) {
    float attack, decay, sustain, release;
    if (env_mode == ENV_PAD) {
        attack = 760.0f;
        decay = 1500.0f;
        sustain = 0.84f;
        release = 3600.0f;
    } else if (env_mode == ENV_PLUCK) {
        attack = 12.0f;
        decay = 720.0f;
        sustain = 0.18f;
        release = 850.0f;
    } else {
        attack = 260.0f;
        decay = 1300.0f;
        sustain = 0.80f;
        release = 2400.0f;
    }

    for (int i = 0; i < VOICES; i++) {
        float scale = voices[i].env_scale;
        jt_env_set(&voices[i].amp, SR, attack * (1.0f + scale),
                   decay * (1.0f + 0.5f * scale), sustain,
                   release * (1.0f + 1.6f * scale));
    }
}

static void note_on(int note, int velocity, int owner) {
    int best = -1;
    float quietest_release = 1e9f;
    uint32_t oldest_age = UINT32_MAX;

    for (int i = 0; i < VOICES; i++) {
        if (voices[i].owner == owner) {
            best = i;
            break;
        }
    }

    if (best < 0) {
        for (int offset = 0; offset < VOICES; offset++) {
            int i = (int)((voice_cursor + (uint32_t)offset) & (VOICES - 1));
            voice_t *v = &voices[i];
            if (v->amp.stage == 0) {
                best = i;
                break;
            }
            if (v->owner < 0) {
                if (v->amp.level < quietest_release) {
                    quietest_release = v->amp.level;
                    best = i;
                }
            } else if (best < 0 && v->age < oldest_age) {
                oldest_age = v->age;
                best = i;
            }
        }
    }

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
    if (sequence_midi_note >= 0) jt_midi_send(0x80, (uint8_t)sequence_midi_note, 0);
    sequence_midi_note = -1;
}

static void start_step(int step) {
    sequence_note_off();

    int offset = pattern[step];
    if (offset < -12 || offset > 24) return;
    int note = 60 + (int)transpose + offset;
    if (note < 0) note = 0;
    if (note > 127) note = 127;
    note_on(note, 108, SEQ_OWNER);
    jt_midi_send(0x90, (uint8_t)note, 108);
    sequence_midi_note = note;
}

static void render(int16_t *out, int n) {
    static uint32_t sample_in_step, step_index = STEPS - 1;
    static uint32_t sequence_note_active;
    static uint32_t reverb_phase;
    static float reverb_now, reverb_prev, half_sample;

    uint32_t step_samples = (uint32_t)(JT_SAMPLE_RATE * 15u) / tempo;
    if (step_samples < 1) step_samples = 1;

    float base_cut = 38.0f + (float)cutoff_control * 0.072f;
    float resonance = (float)resonance_control * (0.85f / 1000.0f);
    float mod = (float)mod_wheel * (1.0f / 127.0f);
    float channel_press = (float)channel_pressure * (1.0f / 127.0f);
    float breath = jt_lfo_next(&filter_lfo) * 1.25f;
    float vibrato_lfo = jt_lfo_next(&pitch_lfo);
    float peak_env = 0.0f;

    for (int v = 0; v < VOICES; v++) {
        voice_t *voice = &voices[v];
        voice->note += (voice->target - voice->note) * voice->glide;
        if (voice->target - voice->note < 0.01f && voice->target - voice->note > -0.01f)
            voice->note = voice->target;
        float pressure = channel_press;
        if (voice->owner >= 0 && voice->pressure > pressure) pressure = voice->pressure;
        float vibrato_depth = (pitch_drift ? 0.06f : 0.0f) + mod * 0.28f + pressure * 0.12f;
        float vibrato = voice->owner >= 0 && voice->held_samples >= JT_SAMPLE_RATE / 3
            ? vibrato_lfo * vibrato_depth : 0.0f;
        float hz = jt_note_hz(voice->note + vibrato);
        jt_osc_hz(&voice->osc[0], hz * (1.0f - voice->detune), SR);
        jt_osc_hz(&voice->osc[1], hz * (1.0f + voice->detune), SR);
        jt_osc_hz(&voice->osc[2], hz * 0.5f, SR);
        float env = filter_env_on ? voice->amp.level * 20.0f : 0.0f;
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
            sequence_note_active = 0;
            sample_in_step = 0;
            step_index = STEPS - 1;
            start_pending = 0;
            step_index = (step_index + 1) & (STEPS - 1);
            playing_step = step_index;
            start_step((int)step_index);
            sequence_note_active = pattern[step_index] >= -12 && pattern[step_index] <= 24;
        } else if (transport && ++sample_in_step >= step_samples) {
            sample_in_step -= step_samples;
            step_index = (step_index + 1) & (STEPS - 1);
            playing_step = step_index;
            start_step((int)step_index);
            sequence_note_active = pattern[step_index] >= -12 && pattern[step_index] <= 24;
        }

        uint32_t gate_samples = step_samples * 72u / 100u;
        if (sequence_note_active && sample_in_step >= gate_samples) {
            note_off(SEQ_OWNER);
            if (sequence_midi_note >= 0) jt_midi_send(0x80, (uint8_t)sequence_midi_note, 0);
            sequence_midi_note = -1;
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
            float wave = jt_softclip((a + b) * 0.62f + sub * 0.16f);
            float level = 0.16f + 0.84f * voice->velocity * voice->velocity;
            mix += jt_svf_next(&voice->filter, wave) * env * level;
        }

        float dry = mix * 0.24f;
        if (reverb_phase == 0) {
            half_sample = dry;
            out[i] = (int16_t)(jt_softclip(dry + reverb_prev) * 30000.0f);
            reverb_phase = 1;
        } else {
            reverb_prev = reverb_now;
            reverb_now = jt_reverb_next(&reverb, 0.5f * (half_sample + dry));
            out[i] = (int16_t)(jt_softclip(dry + reverb_prev * 0.55f) * 30000.0f);
            reverb_phase = 0;
        }
    }
    filter_envelope = peak_env;
}

enum {
    BTN_OSC = 1u << 0,
    BTN_LFO = 1u << 1,
    BTN_FILTER = 1u << 2,
    BTN_AMP = 1u << 3,
    BTN_ARP = 1u << 4,
    BTN_SETTINGS = 1u << 5,
    BTN_SELECT = 1u << 6
};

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

static void draw_display(int step, int bpm, int wave, int env, int edit, int running) {
    char row[17] = "S00 C4 LEAD";
    char note[4];
    int offset = pattern[step];
    int note_num = offset < -12 || offset > 24 ? 60 : 60 + (int)transpose + offset;
    note_name(note_num, note);
    row[1] = (char)('0' + (step + 1) / 10);
    row[2] = (char)('0' + (step + 1) % 10);
    if (offset < -12 || offset > 24) {
        row[4] = '-';
        row[5] = '-';
        row[6] = '-';
    } else {
        row[4] = note[0];
        row[5] = note[1];
        row[6] = note[2];
    }
    row[8] = ENV_NAMES[env][0];
    row[9] = ENV_NAMES[env][1];
    row[10] = ENV_NAMES[env][2];

    jt_oled_clear();
    jt_oled_text(0, 0, "CINEMA 8 VOICE");
    jt_oled_text(0, 8, edit ? "EDIT " : "PLAY ");
    char tempo_text[4] = {
        (char)('0' + bpm / 100),
        (char)('0' + bpm / 10 % 10),
        (char)('0' + bpm % 10),
        0
    };
    jt_oled_text(40, 8, tempo_text);
    jt_oled_text(64, 8, "BPM");
    jt_oled_text(96, 8, WAVE_NAMES[wave]);
    jt_oled_text(0, 16, row);
    if (root_follow) jt_oled_text(88, 16, "ROOT");
    if (!running) jt_oled_text(112, 16, "||");

    jt_oled_line(0, 31, 127, 31, true);
    for (int i = 0; i < STEPS; i++) {
        int value = pattern[i];
        if (value >= -12 && value <= 24) {
            int height = 2 + (value + 12) * 6 / 36;
            for (int y = 31 - height; y < 31; y++)
                jt_oled_line(i * 8 + 2, y, i * 8 + 5, y, true);
        }
        if (i == step) jt_oled_line(i * 8 + 3, 22, i * 8 + 3, 23, true);
        if (running && i == step) jt_oled_line(i * 8 + 1, 24, i * 8 + 6, 24, true);
    }
    jt_oled_flush();
}

static int clamp(int value, int lo, int hi) {
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

int main(void) {
    uint16_t last_keys = 0, stable_keys = 0, playing_keys = 0;
    uint8_t last_panel = 0, stable_panel = 0, seen_panel = 0;
    int empty_keys = 0, warmup = 0, knob_raw[2] = {0, 0};
    int knob_value[2] = {650, 260}, knob_owned[2] = {0, 0};
    int32_t encoder_last, encoder_remainder = 0;
    int bpm = (int)tempo;
    uint8_t event[4];
    uint32_t frame = 0;

    jt_init();
    jt_usb_init();
    for (int i = 0; i < VOICES; i++) {
        float centered = (float)i - 3.5f;
        voices[i].owner = -1;
        voices[i].detune = 0.0038f + centered * 0.00012f;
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
    jt_lfo_hz(&pitch_lfo, 0.11f, SR / JT_AUDIO_BLOCK);
    filter_lfo.wave = JT_LFO_SINE;
    jt_lfo_hz(&filter_lfo, 0.06f, SR / JT_AUDIO_BLOCK);
    reverb.decay = 0.88f;
    reverb.damp = 0.68f;
    set_envelopes();

    for (int i = 0; i < 5; i++) {
        uint8_t panel = panel_read();
        uint16_t keys = jt_keyboard();
        last_panel = stable_panel = seen_panel = panel;
        last_keys = stable_keys = playing_keys = keys;
        knob_raw[0] = jt_pot(JT_ADC_CUTOFF);
        knob_raw[1] = jt_pot(JT_ADC_RESONANCE);
        jt_delay_ms(10);
    }
    encoder_last = jt_encoder();
    jt_audio_init(render);

    for (;;) {
        jt_delay_ms(10);

        uint8_t raw_panel = panel_read();
        if (raw_panel == last_panel) stable_panel = raw_panel;
        last_panel = raw_panel;
        uint8_t pressed = stable_panel & (uint8_t)~seen_panel;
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

        if (pressed & BTN_SETTINGS) edit_mode = !edit_mode;
        if (pressed & BTN_OSC) {
            jt_irq_off();
            wave_mode = (wave_mode + 1) % 3;
            for (int i = 0; i < VOICES; i++) {
                voices[i].osc[0].wave = wave_mode == WAVE_SAW ? JT_WAVE_SAW :
                    wave_mode == WAVE_SQUARE ? JT_WAVE_SQUARE : JT_WAVE_TRIANGLE;
                voices[i].osc[1].wave = voices[i].osc[0].wave;
            }
            jt_irq_on();
        }
        if (pressed & BTN_LFO) pitch_drift = !pitch_drift;
        if (pressed & BTN_FILTER) filter_env_on = !filter_env_on;
        if (pressed & BTN_AMP) {
            env_mode = (env_mode + 1) % 3;
            jt_irq_off();
            set_envelopes();
            jt_irq_on();
        }
        if (pressed & BTN_ARP) {
            jt_irq_off();
            root_follow = !root_follow;
            transpose = root_follow ? last_key_note - 60 : 0;
            jt_irq_on();
        }
        if (pressed & BTN_SELECT) {
            jt_irq_off();
            if (edit_mode) {
                if (pattern[selected_step] < -12 || pattern[selected_step] > 24)
                    pattern[selected_step] = 0;
                else
                    pattern[selected_step] = REST_STEP;
            } else if (transport) {
                transport = 0;
                stop_pending = 1;
            } else {
                transport = 1;
                start_pending = 1;
            }
            jt_irq_on();
        }

        int32_t enc = jt_encoder();
        encoder_remainder += enc - encoder_last;
        encoder_last = enc;
        while (encoder_remainder >= 8) {
            encoder_remainder -= 8;
            if (edit_mode) {
                jt_irq_off();
                if (pattern[selected_step] < -12 || pattern[selected_step] > 24)
                    pattern[selected_step] = 0;
                else
                    pattern[selected_step] = (int8_t)clamp(pattern[selected_step] + 1, -12, 24);
                jt_irq_on();
            } else {
                bpm = clamp(bpm + 1, 60, 180);
                tempo = (uint32_t)bpm;
            }
        }
        while (encoder_remainder <= -8) {
            encoder_remainder += 8;
            if (edit_mode) {
                jt_irq_off();
                if (pattern[selected_step] < -12 || pattern[selected_step] > 24)
                    pattern[selected_step] = 0;
                else
                    pattern[selected_step] = (int8_t)clamp(pattern[selected_step] - 1, -12, 24);
                jt_irq_on();
            } else {
                bpm = clamp(bpm - 1, 60, 180);
                tempo = (uint32_t)bpm;
            }
        }

        uint16_t down = stable_keys & (uint16_t)~playing_keys;
        uint16_t up = playing_keys & (uint16_t)~stable_keys;
        for (int k = 0; k < JT_KEYBOARD_KEYS; k++) {
            uint16_t bit = JT_KEYBOARD_BIT(k);
            int note = 47 + k;
            if (down & bit) {
                if (edit_mode) {
                    selected_step = k;
                } else {
                    jt_irq_off();
                    note_on(note, 100, k + 1);
                    last_key_note = note;
                    if (root_follow) transpose = note - 60;
                    jt_irq_on();
                    jt_midi_send(0x90, (uint8_t)note, 100);
                }
            }
            if ((up & bit) && !edit_mode) {
                jt_irq_off();
                note_off(k + 1);
                jt_irq_on();
                jt_midi_send(0x80, (uint8_t)note, 0);
            }
        }
        playing_keys = stable_keys;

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
        if (filter_env_on) cutoff += (int)(filter_envelope * 100.0f);
        cutoff += (int)(mod_wheel * 100u / 127u);
        cutoff += (int)(channel_pressure * 60u / 127u);
        cutoff = clamp(cutoff, 0, 1000);
        jt_filter((uint16_t)cutoff, (uint16_t)resonance);

        if (++frame >= 5) {
            frame = 0;
            draw_display(edit_mode ? selected_step : (int)playing_step, bpm, (int)wave_mode, (int)env_mode,
                         (int)edit_mode, (int)transport);
        }
    }
}

/* The JT-4000 Expanded firmware itself, running in the browser.
 *
 * expanded.wasm is the firmware's own source built by `make wasm` with core/host/host.c in
 * place of the drivers, the same layer tools/panel.py uses. This file runs it in an AudioWorklet:
 * MIDI goes in as the control changes the editor sends to the synth, sound comes out, and the
 * SysEx dumps and notes the firmware sends come back, so the editor talks to it as to a synth.
 *
 * The firmware's main() is a loop that sleeps (jt_delay_ms). Here it is a coroutine: sleeping
 * parks it with Asyncify and the audio code runs it again until it parks. Asyncify keeps the
 * firmware's frames but not its stack memory, so the firmware has a stack of its own and the
 * two are swapped around every run.
 *
 * Not the real thing: the analog filter is the digital stand-in from host.c, there is no USB, and
 * timing inside a 2 ms block is not that of the chip. Saved tweaks are not kept after a reload.
 */
"use strict";

class JTSim {
  constructor(module) {
    this.state = 0;                       /* 0 normal, 1 parking, 2 resuming (Asyncify) */
    this.started = false;
    const imports = { env: {
      jt_wasm_yield: () => this._yield(),
      jt_wasm_run_firmware: () => this._run(),
    } };
    this.e = new WebAssembly.Instance(module, imports).exports;
    if (this.e._initialize) this.e._initialize();
    const e = this.e;
    this.io = e.jt_wasm_io();
    this.pcm = e.jt_wasm_pcm();
    this.fwSp = e.jt_wasm_stack_top();
    this.park = e.jt_wasm_park();
    const m32 = new Int32Array(e.memory.buffer);
    m32[this.park >> 2] = this.park + 8;                /* Asyncify's record: where it writes next, and where it ends */
    m32[(this.park >> 2) + 1] = this.park + 65536;
    this.input = [0, 0, 0, 4095, 0, 0];
    this.flushes = -1;
  }
  _yield() {
    const e = this.e;
    if (this.state === 2) { e.asyncify_stop_rewind(); this.state = 0; }
    else { e.asyncify_start_unwind(this.park); this.state = 1; }
  }
  _run() {
    const e = this.e, mainSp = e.emscripten_stack_get_current();
    e._emscripten_stack_restore(this.fwSp);
    if (this.started) { this.state = 2; e.asyncify_start_rewind(this.park); } else this.started = true;
    e.jt_wasm_firmware();
    if (this.state === 1) { e.asyncify_stop_unwind(); this.state = 0; }
    this.fwSp = e.emscripten_stack_get_current();
    e._emscripten_stack_restore(mainSp);
  }
  /* A MIDI message of two or three bytes (a program change has two). */
  midi(bytes) { this.e.jt_host_midi(bytes[0], bytes[1], bytes.length > 2 ? bytes[2] : 0); }
  /* The analog knobs and the rest of the panel: buttons, touch keys, keyboard bits, cutoff, resonance (0 to 4095), encoder. */
  setInput(buttons, keys, keyboard, cutoff, resonance, encoder) {
    this.input = [buttons, keys, keyboard, cutoff, resonance, encoder];
    this.e.jt_host_input(...this.input);
  }
  /* Up to 1024 samples of mono sound at 32000 Hz as 16-bit integers. */
  render(frames) {
    this.e.jt_host_audio(this.pcm, frames);
    return new Int16Array(this.e.memory.buffer, this.pcm, frames);
  }
  /* What the firmware sent since the last call, as whole messages. */
  takeMidi() {
    const n = this.e.jt_host_midi_out(this.io, 4096);
    if (!n) return [];
    const b = new Uint8Array(this.e.memory.buffer, this.io, n).slice(), out = [];
    for (let i = 0; i < n;) {
      let j;
      if (b[i] === 0xF0) { j = i; while (j < n && b[j] !== 0xF7) j++; j++; }
      else j = i + (((b[i] & 0xF0) === 0xC0 || (b[i] & 0xF0) === 0xD0) ? 2 : 3);
      out.push(Array.from(b.subarray(i, Math.min(j, n))));
      i = j;
    }
    return out;
  }
  /* The OLED as 128 x 32 bytes (0 or 1), or null if it has not been redrawn since the last call. */
  takeDisplay() {
    const f = this.e.jt_host_display(this.io);
    if (f === this.flushes) return null;
    this.flushes = f;
    return new Uint8Array(this.e.memory.buffer, this.io, 128 * 32).slice();
  }
  leds() { return this.e.jt_host_leds(); }
}

if (typeof AudioWorkletProcessor !== "undefined") {
  class JTProcessor extends AudioWorkletProcessor {
    constructor(opts) {
      super();
      this.sim = new JTSim(opts.processorOptions.module);
      this.queue = [];
      this.calls = 0;
      this.port.onmessage = ev => {
        const m = ev.data;
        if (m.midi) this.queue.push(m.midi);
        else if (m.input) this.sim.setInput(...m.input);
      };
    }
    process(_in, outputs) {
      const out = outputs[0], n = out[0].length;
      /* The firmware has a queue of 64 events; hand it a few at a time so a burst never overruns it. */
      for (let i = 0; i < 12 && this.queue.length; i++) this.sim.midi(this.queue.shift());
      const pcm = this.sim.render(n);
      for (let i = 0; i < n; i++) out[0][i] = pcm[i] / 32768;
      for (let c = 1; c < out.length; c++) out[c].set(out[0]);
      const sent = this.sim.takeMidi();
      if (sent.length) this.port.postMessage({ midi: sent });
      if (++this.calls % 12 === 0) {
        const d = this.sim.takeDisplay();
        if (d) this.port.postMessage({ display: d, leds: this.sim.leds() }, [d.buffer]);
      }
      return true;
    }
  }
  registerProcessor("jt-sim", JTProcessor);
}
if (typeof module !== "undefined") module.exports = { JTSim };

/* Web MIDI for a web view that has none (every iPhone browser: WebKit has no Web MIDI).
 *
 * The app injects this before the page runs. It adds navigator.requestMIDIAccess, enough of the
 * specification for the editor: ports with ids and names, input messages as Uint8Array, output.send,
 * statechange when a port comes or goes, and system exclusive (always allowed). The ports are the
 * ones CoreMIDI shows the app; WebMIDIBridge.swift is the other half.
 *
 * Page to app: window.webkit.messageHandlers.midi.postMessage({ cmd, ... }), cmd one of
 *   "hello"  send me the ports          "send"  { port, data: [bytes] }       "log"  { text }
 * App to page: window.__jtMidi.native([ events ]), an event being
 *   { type: "ports", inputs: [{ id, name, manufacturer }], outputs: [ ... ] }
 *   { type: "message", port, data: [bytes] }
 * Not done: the timestamp of send() (the message goes at once), clear(), MIDI 2.0.
 */
(function () {
  "use strict";
  if (navigator.requestMIDIAccess || window.__jtMidi) return;
  const handler = window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.midi;
  if (!handler) return;
  const post = m => handler.postMessage(m);

  class Port extends EventTarget {
    constructor(info, type) {
      super();
      this.id = info.id; this.name = info.name; this.manufacturer = info.manufacturer || "";
      this.type = type; this.version = "1.0"; this.state = "connected"; this.connection = "closed";
      this._onstate = null;
    }
    open() { this.connection = "open"; return Promise.resolve(this); }
    close() { this.connection = "closed"; return Promise.resolve(this); }
    get onstatechange() { return this._onstate; }
    set onstatechange(f) {
      if (this._onstate) this.removeEventListener("statechange", this._onstate);
      this._onstate = f; if (f) this.addEventListener("statechange", f);
    }
  }
  class MIDIInput extends Port {
    constructor(info) { super(info, "input"); this._onmsg = null; }
    get onmidimessage() { return this._onmsg; }
    set onmidimessage(f) {       /* setting a handler opens the port, as in the specification */
      if (this._onmsg) this.removeEventListener("midimessage", this._onmsg);
      this._onmsg = f; if (f) { this.addEventListener("midimessage", f); this.connection = "open"; }
    }
  }
  class MIDIOutput extends Port {
    constructor(info) { super(info, "output"); }
    send(data) {
      if (this.state !== "connected") throw new DOMException("The port is not connected", "InvalidStateError");
      this.connection = "open";
      post({ cmd: "send", port: this.id, data: Array.from(data) });
    }
    clear() { /* messages go out at once: there is nothing queued */ }
  }
  class MIDIAccess extends EventTarget {
    constructor() {
      super();
      this.inputs = new Map(); this.outputs = new Map(); this.sysexEnabled = true; this._onstate = null;
    }
    get onstatechange() { return this._onstate; }
    set onstatechange(f) {
      if (this._onstate) this.removeEventListener("statechange", this._onstate);
      this._onstate = f; if (f) this.addEventListener("statechange", f);
    }
  }

  const access = new MIDIAccess();
  let waiting = [];
  let first = false;

  function fire(target, port) {
    const e = new Event("statechange");
    e.port = port;
    target.dispatchEvent(e);
  }
  /* Brings one map in line with the list from the app; ports that stay keep their object. */
  function sync(map, list, Cls) {
    const ids = new Set(list.map(p => p.id)), changes = [];
    for (const [id, port] of [...map]) {
      if (!ids.has(id)) { map.delete(id); port.state = "disconnected"; port.connection = "pending"; changes.push(port); }
    }
    for (const info of list) {
      if (!map.has(info.id)) { const port = new Cls(info); map.set(info.id, port); changes.push(port); }
    }
    return changes;
  }
  function onPorts(ev) {
    const changed = sync(access.inputs, ev.inputs, MIDIInput).concat(sync(access.outputs, ev.outputs, MIDIOutput));
    if (!first) { first = true; waiting.forEach(r => r(access)); waiting = []; return; }
    changed.forEach(p => { fire(p, p); fire(access, p); });
  }
  function onMessage(ev) {
    const port = access.inputs.get(ev.port);
    if (!port) return;
    const e = new Event("midimessage");
    e.data = new Uint8Array(ev.data);
    port.dispatchEvent(e);
  }

  window.__jtMidi = {
    native(events) {
      for (const ev of events) {
        try { if (ev.type === "ports") onPorts(ev); else if (ev.type === "message") onMessage(ev); }
        catch (err) { post({ cmd: "log", text: "midi event failed: " + err }); }
      }
    },
  };

  navigator.requestMIDIAccess = function () {
    return new Promise(resolve => {
      if (first) { resolve(access); return; }
      waiting.push(resolve);
      post({ cmd: "hello" });
      setTimeout(() => { if (!first) { first = true; waiting.forEach(r => r(access)); waiting = []; } }, 3000);
    });
  };
  window.addEventListener("error", e => post({ cmd: "log", text: "page error: " + e.message + " (" + (e.filename || "").split("/").pop() + ":" + e.lineno + ")" }));
  window.addEventListener("unhandledrejection", e => post({ cmd: "log", text: "page rejection: " + e.reason }));
})();

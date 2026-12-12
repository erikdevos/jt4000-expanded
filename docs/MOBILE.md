# The editor on a phone or tablet

Status 2026-12-12. The page is laid out for touch screens and installs as a web app. Safari has no Web
MIDI, so the way to the synth from an iPhone is a small app of our own (`ios/`) that adds it. That app
is written and its pieces are tested on a Mac with the real synth, but it has not run on an iPhone yet.

## What was built

- **Three layouts.** 1100 px and wider: the desktop layout. 700 to 1099 px (a tablet, or a phone on its side):
  the same with two columns of panels. Under 700 px (a phone upright): a bar along the bottom switches
  the four screens, the panels stack, and the controls are bigger. A phone on its side keeps the rail on
  the left and a thinner header and piano.
- **Touch.** Knobs drag up and down as before; a double tap on a knob or its name resets it (browsers send no
  double-click to a touch screen). Touching a control shows its explanation, where the desktop shows it on
  hover. The piano keys are wider and the visible octave follows the octave buttons. Controls on a touch screen
  are at least about 36 px tall.
- **Web app.** `manifest.webmanifest`, icons (`tools/make_icons.py` draws them), the iOS meta tags and a
  service worker (`editor/sw.js`) so that "Add to Home Screen" gives a full-screen app that opens offline.
  The service worker is network first, so while you are online you always get the current files.
- **A message instead of a dead button.** Without Web MIDI the page says so when it opens, and why.
- `just site` builds the editor as a static folder, `build/site/`, to put on any web host. A phone needs
  https for the simulator (browsers switch AudioWorklet off on plain http) and for the service worker.
  `--release` leaves the list of uncommitted files out of the page.

## The problem: Safari has no Web MIDI

Safari on iOS and iPadOS does not implement Web MIDI, and WebUSB is not there either. Every browser
on an iPhone uses Safari's engine, so Chrome for iOS has none either. The editor therefore cannot
talk to the synth over USB-C from Safari. The simulator, the patch editor and the step editor work
there; sending to a synth does not.

Ways to reach the synth from an iPhone:

1. **The app of our own** (`ios/`, below). This is what was built.
2. **A third-party browser app that adds Web MIDI** (several exist, for example "Web MIDI Browser").
   Not tried. Open questions: does it allow SysEx, does it show the synth's port, does the AudioWorklet
   simulator run in it. The editor is served on the local network by `just editor-lan` for such a test.
3. **Nothing.** Use the phone for the simulator and for building patterns and patches, and move them to
   the synth from a computer (patches export as files).

## The app (`ios/`)

A web view that shows the editor, and Web MIDI on top of CoreMIDI so that the editor finds the synth on
the USB-C port. Not an App Store app: you sign it yourself and put it on your own phone.

- `ios/Shared/webmidi-polyfill.js` is `navigator.requestMIDIAccess` for the page: ports, messages as
  `Uint8Array`, `output.send`, system exclusive, and `statechange` when the cable goes in or out.
- `ios/Shared/WebMIDIBridge.swift` is the other half, on CoreMIDI. `MIDIStreamParser.swift` cuts the
  incoming bytes into whole messages (a SysEx dump can arrive in pieces, and the MIDI clock falls in
  between). Events go to the page in batches, so the clock costs one call a burst, not one a message.
- `ios/Shared/LocalServer.swift` is a web server inside the app, on 127.0.0.1 only. The editor files are in
  the app; the simulator needs a secure page (an AudioWorklet is refused on `file://`) and a fetch of its
  wasm file, and `http://127.0.0.1` gives both. The port is fixed (48760) because saved patches live per
  origin: a port that changed each launch would lose them.
- `ios/App/AppDelegate.swift` is the app: the web view, the dialogs the page uses (`confirm`), the Export
  buttons (a download goes to the share sheet) and sound that plays with the silent switch on.
- `ios/build.sh` packs it all as an unsigned `.ipa`; `ios/MacHarness` runs the same bridge and server in a
  Mac window and takes pictures of the screens.

**Build it.** Xcode is not needed on your own Mac: the workflow `.github/workflows/ios.yml` builds the
`.ipa` on a GitHub Mac (Actions tab, "Run workflow", then download the artifact). With Xcode installed,
`just ios-ipa` does the same locally. On a private repository a Mac minute counts ten times.

**Put it on the phone.** Sign the `.ipa` with your own Apple ID using a sideloading tool such as AltStore or
Sideloadly (they replace the bundle id with one of yours). On the iPhone, switch on Developer Mode
(Settings, Privacy and Security). With a free Apple ID the app stops working after seven days and has to be
signed again; AltStore can do that by itself while the phone and the Mac are on the same wifi. A paid
developer account lasts a year.

## Looking at the layout without a phone

`just ios-harness --shots DIR --size 402x874 --insets 62,34,0,0` draws the four screens and the preset list with
WebKit, the engine of the phone, at a phone's size, and writes `DIR/patch.png`, `play.png`, `seq.png`, `inv.png` and
`presets.png`. A Mac has no notch and no finger, so the program tells the page what a phone would: the safe-area
insets (top, bottom, left, right) and a coarse pointer. Sizes to look at: 402x874 with 62,34,0,0 (iPhone 16 Pro
upright), 874x402 with 0,21,62,62 (on its side), 375x667 with 20,0,0,0 (a small iPhone) and 820x800 with 24,20,0,0
(an iPad). The picture is as tall as the screen of the Mac allows, so a very tall size comes out shorter.

Chromium draws some of it differently (the sequencer header of 16 steps with note names overlapped in WebKit and not
in Chromium), so this is the better check than the browser pane.

## Tested, and not

On a Mac (`just ios-test`, `just ios-harness --selftest`, `--click-sim`), WebKit, the same engine as the
phone, with the real synth on USB:

- The parser: 16 cases, including SysEx in pieces, running status and the clock inside other messages.
- The bridge: the page sees the port, Connect reads the synth (the dump arrives, so SysEx goes both ways),
  the load report arrives.
- The server: the page is a secure context, `AudioWorkletNode` exists, a 32 kHz `AudioContext` is honoured,
  the wasm file loads, and after a real click the simulator runs (`running`, 32000 Hz). Without a click
  `resume()` waits, as on any browser: the editor now calls it right in the click, since Safari is strict
  about that.
- The app's Swift code type-checks against the iOS API (as Mac Catalyst). It has not been compiled for an
  iPhone, because Xcode is not installed here.

Not run: the app on an iPhone, the workflow on GitHub, signing and installing, the share sheet for
exports, the dialogs, whether the iPhone powers the synth from its USB-C port (the synth asks the bus for
500 mA; a powered hub may be needed), whether iOS gives the app the synth's CoreMIDI port, and how the
simulator behaves under real touch.

## What to check on a real phone

None of this was run on an iPhone or in Safari itself. What was run: Chromium with the page at 375 × 812,
844 × 390, 768 × 1024 and 1024 × 768, and touch events made by script for the double tap.

- Does the simulator start in Safari? It needs `AudioContext({ sampleRate: 32000 })`, an AudioWorklet and a
  WebAssembly module handed to the worklet. The page warns when the browser runs at another rate.
- Do the knobs, the piano (several fingers at once) and the roll behave under real fingers?
- Does the layout respect the notch and the home bar (`viewport-fit=cover`, safe-area insets)?
- Does the service worker keep the page for offline use, and does "Add to Home Screen" show the icon?
- Hardware: an iPhone 15 or newer has USB-C. The synth asks the bus for 500 mA. Whether the phone powers it, or a
  powered hub is needed, has not been tried.

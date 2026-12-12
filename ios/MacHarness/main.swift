/* Try the Web MIDI bridge on a Mac, with the real synth, before it goes to a phone.
 *
 *   just ios-harness                 opens the editor in a window that has the bridge
 *   just ios-harness -- --selftest   no window: connects, reads the synth, starts the simulator, prints, exits
 *   just ios-harness --shots DIR --size 402x874 --insets 62,34,0,0
 *                                    pictures of the four screens as WebKit draws them at a phone's size, with
 *                                    the notch insets and touch sizes a phone has (a Mac has neither)
 *
 * The editor is served by the same LocalServer the phone app uses, from the editor folder (or the folder
 * after --dir), so this exercises the same path: server, secure context, bridge. --url loads another page
 * instead. This program and the app on the phone share ios/Shared.
 */
import Cocoa
import WebKit

final class Harness: NSObject, NSApplicationDelegate, WKNavigationDelegate {
    var window: NSWindow?
    let bridge = WebMIDIBridge()
    var web: WKWebView!
    let selftest = CommandLine.arguments.contains("--selftest")
    let clickSim = CommandLine.arguments.contains("--click-sim")
    var shotsDir: String? { value(after: "--shots") }
    func value(after flag: String) -> String? {
        let a = CommandLine.arguments
        if let i = a.firstIndex(of: flag), i + 1 < a.count { return a[i + 1] }
        return nil
    }
    var url: URL?
    var server: LocalServer?

    func applicationDidFinishLaunching(_ note: Notification) {
        let args = CommandLine.arguments
        if let i = args.firstIndex(of: "--url"), i + 1 < args.count { url = URL(string: args[i + 1]) }
        if url == nil {
            var dir = "editor"
            if let i = args.firstIndex(of: "--dir"), i + 1 < args.count { dir = args[i + 1] }
            let srv = LocalServer(root: URL(fileURLWithPath: dir, isDirectory: true))
            guard let port = try? srv.start() else { print("cannot start the local server"); exit(2) }
            server = srv
            url = URL(string: "http://127.0.0.1:\(port)/")!
            print("serving \(dir) on port \(port)")
        }
        let config = WKWebViewConfiguration()
        config.mediaTypesRequiringUserActionForPlayback = []
        let path = Bundle.main.bundlePath + "/../ios/Shared/webmidi-polyfill.js"
        let candidates = [CommandLine.arguments.first(where: { $0.hasSuffix(".js") }), path, "ios/Shared/webmidi-polyfill.js"]
        guard let file = candidates.compactMap({ $0 }).first(where: { FileManager.default.fileExists(atPath: $0) }),
              let polyfill = try? String(contentsOfFile: file, encoding: .utf8) else {
            print("cannot find ios/Shared/webmidi-polyfill.js: run this from the repository root"); exit(2)
        }
        bridge.onLog = { print("page: \($0)") }
        bridge.install(in: config, polyfill: polyfill)
        var size = NSSize(width: 1280, height: 800)
        if let v = value(after: "--size")?.split(separator: "x"), v.count == 2, let w = Double(v[0]), let h = Double(v[1]) {
            size = NSSize(width: w, height: h)
        }
        web = WKWebView(frame: NSRect(origin: .zero, size: size), configuration: config)
        web.navigationDelegate = self
        bridge.webView = web
        if !selftest || clickSim || shotsDir != nil {
            let w = NSWindow(contentRect: web.frame, styleMask: [.titled, .closable, .resizable, .miniaturizable],
                             backing: .buffered, defer: false)
            w.title = "JT-4000 Editor (bridge test)"
            w.contentView = web
            w.makeKeyAndOrderFront(nil)
            window = w
            if clickSim || shotsDir != nil { w.alphaValue = 0.01; w.styleMask = [.borderless]; w.setFrameOrigin(NSPoint(x: 0, y: 0)) }
            NSApp.activate(ignoringOtherApps: true)
        }
        web.load(URLRequest(url: url!))
    }

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        if clickSim { DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { self.clickSimulatorButton() }; return }
        if let dir = shotsDir { DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { self.shoot(dir) }; return }
        guard selftest else { return }
        // press Connect the way a person would, then give the synth a moment to answer the dump request
        webView.evaluateJavaScript("typeof navigator.requestMIDIAccess") { [self] r, _ in
            print("navigator.requestMIDIAccess: \(r ?? "?")")
            webView.evaluateJavaScript("document.querySelector('#connectBtn').click()") { _, e in if let e { print("Connect failed: \(e)") } }
            DispatchQueue.main.asyncAfter(deadline: .now() + 3) { self.report() }
        }
    }

    func report() {
        let js = """
        (() => { const S = window.__editor.S; return JSON.stringify({
          status: document.querySelector('#statusTxt').textContent,
          inputs: S.midi ? [...S.midi.inputs.values()].map(p => p.name) : null,
          outputs: S.midi ? [...S.midi.outputs.values()].map(p => p.name) : null,
          live: S.live, preset: S.preset, patchBytes: S.patch.length, bpm: S.synth.bpm, synthKnown: S.synth.known,
          banner: document.querySelector('#banner').hidden ? '' : document.querySelector('#banner').textContent,
          cpu: document.querySelector('#cpuTxt').textContent
        }); })()
        """
        web.evaluateJavaScript(js) { r, e in
            print("editor sees: \(r ?? "nothing") \(e.map { "error: \($0)" } ?? "")")
            self.simulator()
        }
    }

    /// Starts the browser simulator: this needs a secure context, an AudioWorklet and the wasm file.
    /// Not awaited: a sound context that needs a tap to start would hold the call for ever.
    func simulator() {
        web.evaluateJavaScript("window.__editor.useSim().catch(e => { window.__simError = String(e) }); 0") { _, e in
            if let e { print("simulator call failed: \(e)") }
            DispatchQueue.main.asyncAfter(deadline: .now() + 4) { self.simulatorReport() }
        }
    }

    func simulatorReport() {
        let js = """
        (() => { const E = window.__editor; return JSON.stringify({
          secureContext: window.isSecureContext, audioWorklet: typeof AudioWorkletNode,
          simOn: E.sim.on, ctxState: E.sim.ctx ? E.sim.ctx.state : null, ctxRate: E.sim.ctx ? E.sim.ctx.sampleRate : null,
          error: window.__simError || null,
          banner: document.querySelector('#banner').hidden ? '' : document.querySelector('#banner').textContent,
          toast: document.querySelector('.toast') ? document.querySelector('.toast').textContent : ''
        }); })()
        """
        web.evaluateJavaScript(js) { r, e in
            print("simulator: \(r ?? "nothing") \(e.map { "error: \($0)" } ?? "")")
            if self.clickSim { exit(0) }
            self.probe()
        }
    }

    /// The simulator's start-up steps one by one, each with a time limit, to see which one WebKit holds up.
    func probe() {
        let js = """
        (async () => {
          const out = {}, limit = (p, ms) => Promise.race([p, new Promise((_, no) => setTimeout(() => no(new Error("no answer in " + ms + " ms")), ms))]);
          const step = async (name, fn) => { const t = performance.now(); try { await limit(fn(), 4000); out[name] = "ok " + Math.round(performance.now() - t) + " ms"; return true; } catch (e) { out[name] = "FAILED: " + e.message; return false; } };
          let ctx, module;
          await step("context 32 kHz", async () => { ctx = new AudioContext({ sampleRate: 32000 }); out.rate = ctx.sampleRate; out.state0 = ctx.state; });
          await step("fetch wasm", async () => { const r = await fetch("expanded.wasm"); module = await WebAssembly.compile(await r.arrayBuffer()); });
          await step("addModule", async () => { await ctx.audioWorklet.addModule("sim-worklet.js"); });
          await step("worklet node", async () => { new AudioWorkletNode(ctx, "jt-sim", { numberOfInputs: 0, outputChannelCount: [1], processorOptions: { module } }); });
          await step("resume", async () => { await ctx.resume(); out.state1 = ctx.state; });
          return JSON.stringify(out);
        })()
        """
        web.callAsyncJavaScript("return await " + js, arguments: [:], in: nil, in: .page) { result in
            switch result {
            case .success(let r): print("probe: \(r)")
            case .failure(let e): print("probe failed: \(e.localizedDescription)")
            }
            exit(0)
        }
    }
    /// Pictures of each screen. The page is told what a phone would tell it: the safe-area insets (a Mac has none)
    /// and that the pointer is coarse (a finger), by rewriting those two things in its style sheets.
    func shoot(_ dir: String) {
        let insets = (value(after: "--insets") ?? "0,0,0,0").split(separator: ",").map { String($0) }
        let t = insets.count == 4 ? insets : ["0", "0", "0", "0"]
        let shim = """
        document.querySelectorAll('style').forEach(s => { s.textContent = s.textContent
          .replace(/env\\(safe-area-inset-top, 0px\\)/g, '\(t[0])px').replace(/env\\(safe-area-inset-bottom, 0px\\)/g, '\(t[1])px')
          .replace(/env\\(safe-area-inset-left, 0px\\)/g, '\(t[2])px').replace(/env\\(safe-area-inset-right, 0px\\)/g, '\(t[3])px')
          .replace(/\\(pointer: coarse\\)/g, '(min-width: 0px)'); });
        window.__go = i => document.querySelectorAll('.rail button')[i].click();
        [innerWidth, innerHeight].join('x')
        """
        try? FileManager.default.createDirectory(atPath: dir, withIntermediateDirectories: true)
        web.evaluateJavaScript(shim) { [self] r, e in
            print("page size \(r ?? "?") \(e.map { "error: \($0)" } ?? "")")
            let names = ["patch", "play", "seq", "inv", "presets"]
            func next(_ i: Int) {
                if i == names.count { exit(0) }
                let action = i < 4 ? "window.__go(\(i))" : "document.querySelector('#openPresets').click()"
                web.evaluateJavaScript("\(action); 0") { _, _ in
                    DispatchQueue.main.asyncAfter(deadline: .now() + 0.8) {
                        self.web.takeSnapshot(with: nil) { image, _ in
                            if let image, let tiff = image.tiffRepresentation, let rep = NSBitmapImageRep(data: tiff),
                               let png = rep.representation(using: .png, properties: [:]) {
                                let path = "\(dir)/\(names[i]).png"
                                try? png.write(to: URL(fileURLWithPath: path))
                                print("wrote \(path)")
                            }
                            next(i + 1)
                        }
                    }
                }
            }
            next(0)
        }
    }

    /// A real mouse click on the Simulator button, so the page gets the user gesture a phone tap would give.
    func clickSimulatorButton() {
        web.evaluateJavaScript("(() => { const r = document.querySelector('#simBtn').getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2]; })()") { [self] r, _ in
            guard let xy = r as? [Double], let w = window else { print("no Simulator button"); exit(1) }
            let point = NSPoint(x: xy[0], y: w.contentView!.bounds.height - xy[1])
            for type in [NSEvent.EventType.leftMouseDown, .leftMouseUp] {
                if let e = NSEvent.mouseEvent(with: type, location: point, modifierFlags: [], timestamp: ProcessInfo.processInfo.systemUptime,
                                              windowNumber: w.windowNumber, context: nil, eventNumber: 0, clickCount: 1, pressure: 1) {
                    w.sendEvent(e)
                }
            }
            print("clicked the Simulator button at \(Int(xy[0])),\(Int(xy[1]))")
            DispatchQueue.main.asyncAfter(deadline: .now() + 5) { self.simulatorReport() }
        }
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool { true }
}

setvbuf(stdout, nil, _IONBF, 0)
let app = NSApplication.shared
let harness = Harness()
app.delegate = harness
app.setActivationPolicy(.regular)
app.run()

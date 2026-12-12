/* The other half of webmidi-polyfill.js: gives a web view Web MIDI, backed by CoreMIDI.
 *
 * The same file builds for iOS (the app) and for macOS (the test program in ios/MacHarness), so the
 * bridge can be tried against the real synth on a Mac before it goes to a phone.
 */
import CoreMIDI
import Foundation
import WebKit

final class WebMIDIBridge: NSObject, WKScriptMessageHandler {
    weak var webView: WKWebView?
    /// Called with text the page logs or the bridge reports; the test program prints it.
    var onLog: ((String) -> Void)?

    private var client = MIDIClientRef()
    private var inPort = MIDIPortRef()
    private var outPort = MIDIPortRef()
    private var sources: [MIDIUniqueID: SourceState] = [:]   // connected inputs
    private var destinations: [MIDIUniqueID: MIDIEndpointRef] = [:]
    private let lock = NSLock()
    private var pending: [[String: Any]] = []
    private var flushScheduled = false

    /// One per connected source: its parser and the id the page knows it by.
    private final class SourceState {
        let id: String
        let endpoint: MIDIEndpointRef
        var parser = MIDIStreamParser()
        init(id: String, endpoint: MIDIEndpointRef) { self.id = id; self.endpoint = endpoint }
    }

    // MARK: setup

    /// Adds the polyfill and the message handler to a web view configuration, and starts CoreMIDI.
    func install(in config: WKWebViewConfiguration, polyfill: String) {
        let script = WKUserScript(source: polyfill, injectionTime: .atDocumentStart, forMainFrameOnly: true)
        config.userContentController.addUserScript(script)
        config.userContentController.add(self, name: "midi")
        startMIDI()
    }

    private func startMIDI() {
        MIDIClientCreateWithBlock("JT-4000 Editor" as CFString, &client) { [weak self] note in
            if note.pointee.messageID == .msgSetupChanged || note.pointee.messageID == .msgObjectAdded
                || note.pointee.messageID == .msgObjectRemoved {
                DispatchQueue.main.async { self?.rescan() }
            }
        }
        MIDIInputPortCreateWithBlock(client, "in" as CFString, &inPort) { [weak self] list, refCon in
            guard let self, let refCon else { return }
            let state = Unmanaged<SourceState>.fromOpaque(refCon).takeUnretainedValue()
            self.receive(list, state)
        }
        MIDIOutputPortCreate(client, "out" as CFString, &outPort)
        rescan()
    }

    // MARK: ports

    private static func string(_ obj: MIDIObjectRef, _ prop: CFString) -> String {
        var s: Unmanaged<CFString>?
        MIDIObjectGetStringProperty(obj, prop, &s)
        return (s?.takeRetainedValue() as String?) ?? ""
    }
    private static func uid(_ obj: MIDIObjectRef) -> MIDIUniqueID {
        var v: Int32 = 0
        MIDIObjectGetIntegerProperty(obj, kMIDIPropertyUniqueID, &v)
        return v
    }

    /// Looks at what CoreMIDI offers now, connects new inputs, forgets the gone, tells the page.
    func rescan() {
        var inputs: [[String: Any]] = [], outputs: [[String: Any]] = []
        var seen = Set<MIDIUniqueID>()
        for i in 0..<MIDIGetNumberOfSources() {
            let ep = MIDIGetSource(i)
            let uid = Self.uid(ep)
            seen.insert(uid)
            if sources[uid] == nil {
                let st = SourceState(id: "in-\(uid)", endpoint: ep)
                sources[uid] = st
                MIDIPortConnectSource(inPort, ep, Unmanaged.passUnretained(st).toOpaque())
            }
            inputs.append(["id": "in-\(uid)", "name": Self.string(ep, kMIDIPropertyName),
                           "manufacturer": Self.string(ep, kMIDIPropertyManufacturer)])
        }
        for (uid, st) in sources where !seen.contains(uid) {
            MIDIPortDisconnectSource(inPort, st.endpoint)
            sources[uid] = nil
        }
        destinations = [:]
        for i in 0..<MIDIGetNumberOfDestinations() {
            let ep = MIDIGetDestination(i)
            let uid = Self.uid(ep)
            destinations[uid] = ep
            outputs.append(["id": "out-\(uid)", "name": Self.string(ep, kMIDIPropertyName),
                            "manufacturer": Self.string(ep, kMIDIPropertyManufacturer)])
        }
        push(["type": "ports", "inputs": inputs, "outputs": outputs])
    }

    // MARK: input

    private func receive(_ list: UnsafePointer<MIDIPacketList>, _ state: SourceState) {
        let mutable = UnsafeMutablePointer(mutating: list)
        var packet = withUnsafeMutablePointer(to: &mutable.pointee.packet) { $0 }
        for _ in 0..<Int(list.pointee.numPackets) {
            let length = Int(packet.pointee.length)
            let data = UnsafeRawPointer(packet).advanced(by: MemoryLayout<UInt64>.size + MemoryLayout<UInt16>.size)
            let bytes = Array(UnsafeRawBufferPointer(start: data, count: length))
            let messages: [[UInt8]] = lock.withLock { state.parser.feed(bytes) }
            for m in messages { push(["type": "message", "port": state.id, "data": m.map { Int($0) }]) }
            packet = MIDIPacketNext(packet)
        }
    }

    // MARK: output

    private func send(port: String, bytes: [UInt8]) {
        guard port.hasPrefix("out-"), let uid = Int32(port.dropFirst(4)), let dest = destinations[uid],
              !bytes.isEmpty else { return }
        let size = max(1024, bytes.count + 64)
        let buffer = UnsafeMutableRawPointer.allocate(byteCount: size, alignment: 4)
        defer { buffer.deallocate() }
        let list = buffer.bindMemory(to: MIDIPacketList.self, capacity: 1)
        let packet = MIDIPacketListInit(list)
        // one packet holds the whole message, a long system-exclusive one included
        _ = bytes.withUnsafeBufferPointer { MIDIPacketListAdd(list, size, packet, 0, bytes.count, $0.baseAddress!) }
        MIDISend(outPort, dest, list)
    }

    // MARK: page <-> app

    func userContentController(_ ucc: WKUserContentController, didReceive message: WKScriptMessage) {
        guard message.name == "midi", let body = message.body as? [String: Any], let cmd = body["cmd"] as? String
        else { return }
        switch cmd {
        case "hello": rescan()
        case "send":
            if let port = body["port"] as? String, let data = body["data"] as? [Any] {
                send(port: port, bytes: data.compactMap { ($0 as? NSNumber).map { UInt8(truncatingIfNeeded: $0.intValue) } })
            }
        case "log": onLog?(body["text"] as? String ?? "")
        default: break
        }
    }

    /// Queues an event for the page. Events are handed over in batches, so a burst (the MIDI clock)
    /// costs one call into the web view, not one for each message.
    private func push(_ event: [String: Any]) {
        lock.lock()
        pending.append(event)
        let schedule = !flushScheduled
        flushScheduled = true
        lock.unlock()
        if schedule { DispatchQueue.main.async { [weak self] in self?.flush() } }
    }

    private func flush() {
        lock.lock()
        let batch = pending
        pending = []
        flushScheduled = false
        lock.unlock()
        guard !batch.isEmpty, let web = webView,
              let json = try? JSONSerialization.data(withJSONObject: batch),
              let text = String(data: json, encoding: .utf8) else { return }
        web.evaluateJavaScript("window.__jtMidi && window.__jtMidi.native(\(text))", completionHandler: nil)
    }
}

private extension NSLock {
    func withLock<T>(_ body: () -> T) -> T { lock(); defer { unlock() }; return body() }
}

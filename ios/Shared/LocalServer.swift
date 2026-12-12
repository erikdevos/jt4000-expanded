/* A web server that only the app itself can reach, for the editor files that are inside the app.
 *
 * Why not load the files straight from the app folder: the simulator needs a secure context (an
 * AudioWorklet is refused without one) and needs to fetch its wasm file. A page on http://127.0.0.1 is
 * a secure context and can fetch, a page on file:// can do neither in a web view. The server listens
 * on the loopback interface only, so nothing on the network can open it.
 *
 * The port is fixed: the browser keeps saved patches and sessions per origin, and a port that changes
 * for each launch would make them vanish. If the fixed port is taken the server takes any free one
 * (and the saved data will not be found until the port is free again).
 */
import Foundation
import Network

final class LocalServer {
    static let preferredPort: UInt16 = 48760

    private let root: URL
    private let queue = DispatchQueue(label: "jt4000.localserver")
    private var listener: NWListener?
    private(set) var port: UInt16 = 0

    init(root: URL) { self.root = root.standardizedFileURL }

    /// Starts listening; returns the port. Blocks for a moment until the listener is ready.
    func start() throws -> UInt16 {
        for candidate in [Self.preferredPort, 0] {
            if let p = try? listen(on: candidate) { port = p; return p }
        }
        throw NSError(domain: "LocalServer", code: 1, userInfo: [NSLocalizedDescriptionKey: "no port to listen on"])
    }

    private func listen(on wanted: UInt16) throws -> UInt16 {
        let params = NWParameters.tcp
        params.requiredInterfaceType = .loopback
        params.allowLocalEndpointReuse = true
        let l = wanted == 0 ? try NWListener(using: params)
                            : try NWListener(using: params, on: NWEndpoint.Port(rawValue: wanted)!)
        let ready = DispatchSemaphore(value: 0)
        var failed = false
        l.stateUpdateHandler = { state in
            switch state {
            case .ready: ready.signal()
            case .failed, .cancelled: failed = true; ready.signal()
            default: break
            }
        }
        l.newConnectionHandler = { [weak self] conn in self?.serve(conn) }
        l.start(queue: queue)
        if ready.wait(timeout: .now() + 5) == .timedOut || failed || l.port == nil {
            l.cancel()
            throw NSError(domain: "LocalServer", code: 2)
        }
        listener = l
        return l.port!.rawValue
    }

    func stop() { listener?.cancel(); listener = nil }

    // MARK: connections

    private func serve(_ conn: NWConnection) {
        conn.start(queue: queue)
        read(conn, buffer: Data())
    }

    private func read(_ conn: NWConnection, buffer: Data) {
        conn.receive(minimumIncompleteLength: 1, maximumLength: 16 * 1024) { [weak self] data, _, done, error in
            guard let self else { return }
            var buf = buffer
            if let data { buf.append(data) }
            if buf.range(of: Data("\r\n\r\n".utf8)) != nil || buf.count > 32 * 1024 || done || error != nil {
                self.respond(conn, to: buf)
            } else {
                self.read(conn, buffer: buf)
            }
        }
    }

    private static let types = [
        "html": "text/html; charset=utf-8", "js": "text/javascript; charset=utf-8", "mjs": "text/javascript; charset=utf-8",
        "css": "text/css; charset=utf-8", "json": "application/json", "webmanifest": "application/manifest+json",
        "wasm": "application/wasm", "svg": "image/svg+xml", "png": "image/png", "ico": "image/x-icon",
        "txt": "text/plain; charset=utf-8",
    ]

    private func respond(_ conn: NWConnection, to request: Data) {
        let head = String(decoding: request.prefix(while: { $0 != 0x0D && $0 != 0x0A }), as: UTF8.self)
        let parts = head.split(separator: " ")
        var status = "200 OK", type = "text/plain; charset=utf-8", body = Data()
        let isHead = parts.first == "HEAD"
        if parts.count < 2 || !(parts[0] == "GET" || parts[0] == "HEAD") {
            status = "405 Method Not Allowed"
        } else if let file = resolve(String(parts[1])), let data = try? Data(contentsOf: file) {
            body = data
            type = Self.types[file.pathExtension.lowercased()] ?? "application/octet-stream"
        } else {
            status = "404 Not Found"
            body = Data("Not found".utf8)
        }
        var out = Data("HTTP/1.1 \(status)\r\nContent-Type: \(type)\r\nContent-Length: \(body.count)\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n".utf8)
        if !isHead { out.append(body) }
        conn.send(content: out, contentContext: .finalMessage, isComplete: true, completion: .contentProcessed { _ in conn.cancel() })
    }

    /// The file a request path means, or nil: outside the folder, or not there.
    private func resolve(_ target: String) -> URL? {
        var path = target.split(separator: "?", maxSplits: 1, omittingEmptySubsequences: false).first.map(String.init) ?? "/"
        path = path.removingPercentEncoding ?? path
        if path.hasSuffix("/") { path += "index.html" }
        if path.split(separator: "/").contains("..") { return nil }
        let url = root.appendingPathComponent(path).standardizedFileURL
        guard url.path.hasPrefix(root.path) else { return nil }
        var isDir: ObjCBool = false
        guard FileManager.default.fileExists(atPath: url.path, isDirectory: &isDir), !isDir.boolValue else { return nil }
        return url
    }
}

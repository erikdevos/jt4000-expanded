/* The JT-4000 Editor app: the editor in a web view, with Web MIDI on top of CoreMIDI.
 *
 * What it does, in short: starts the local server for the editor files that are inside the app, makes a
 * web view that has the MIDI bridge (ios/Shared), opens http://127.0.0.1:<port>/, and gives the page the
 * few things a browser would: dialogs (confirm), file downloads (export) and sound that plays with the
 * silent switch on. Everything else is the page itself.
 */
import AVFoundation
import UIKit
import WebKit

@main
final class AppDelegate: UIResponder, UIApplicationDelegate {
    var window: UIWindow?

    func application(_ application: UIApplication,
                     didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?) -> Bool {
        // sound of the simulator is music: it must play with the ring/silent switch on silent
        try? AVAudioSession.sharedInstance().setCategory(.playback, mode: .default, options: [])
        try? AVAudioSession.sharedInstance().setActive(true)
        let w = UIWindow(frame: UIScreen.main.bounds)
        w.rootViewController = EditorViewController()
        w.backgroundColor = EditorViewController.background
        w.makeKeyAndVisible()
        window = w
        return true
    }
}

final class EditorViewController: UIViewController, WKNavigationDelegate, WKUIDelegate, WKDownloadDelegate {
    static let background = UIColor(red: 0.059, green: 0.067, blue: 0.082, alpha: 1)   // same as the page's theme-color

    private let bridge = WebMIDIBridge()
    private var web: WKWebView!
    private var server: LocalServer?
    private var downloadTarget: URL?

    override var preferredStatusBarStyle: UIStatusBarStyle { .lightContent }

    override func loadView() {
        let config = WKWebViewConfiguration()
        config.allowsInlineMediaPlayback = true
        config.mediaTypesRequiringUserActionForPlayback = []
        if let url = Bundle.main.url(forResource: "webmidi-polyfill", withExtension: "js"),
           let source = try? String(contentsOf: url, encoding: .utf8) {
            bridge.install(in: config, polyfill: source)
        }
        web = WKWebView(frame: .zero, configuration: config)
        web.navigationDelegate = self
        web.uiDelegate = self
        web.isOpaque = false
        web.backgroundColor = Self.background
        web.scrollView.backgroundColor = Self.background
        web.scrollView.contentInsetAdjustmentBehavior = .never     // the page handles the notch with env(safe-area-inset-*)
        web.scrollView.bounces = false
        web.allowsBackForwardNavigationGestures = false
        if #available(iOS 16.4, *) { web.isInspectable = true }    // Safari on a Mac can inspect it while it is plugged in
        bridge.webView = web
        view = web
    }

    override func viewDidLoad() {
        super.viewDidLoad()
        guard let editor = Bundle.main.url(forResource: "Editor", withExtension: nil) else {
            return show("The editor files are missing from the app.")
        }
        let srv = LocalServer(root: editor)
        do {
            let port = try srv.start()
            server = srv
            web.load(URLRequest(url: URL(string: "http://127.0.0.1:\(port)/")!))
        } catch {
            show("Could not start the local server: \(error.localizedDescription)")
        }
    }

    private func show(_ message: String) {
        web.loadHTMLString("<meta name=viewport content='width=device-width'><body style='background:#0f1115;color:#e8e8e8;font:17px -apple-system;padding:32px'>\(message)</body>", baseURL: nil)
    }

    // MARK: web view

    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) { webView.reload() }

    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction,
                 decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        if action.shouldPerformDownload { return decisionHandler(.download) }
        // links to other sites (the docs) open in Safari, not inside the editor
        if let url = action.request.url, action.navigationType == .linkActivated, url.host != "127.0.0.1" {
            UIApplication.shared.open(url)
            return decisionHandler(.cancel)
        }
        decisionHandler(.allow)
    }

    func webView(_ webView: WKWebView, decidePolicyFor response: WKNavigationResponse,
                 decisionHandler: @escaping (WKNavigationResponsePolicy) -> Void) {
        decisionHandler(response.canShowMIMEType ? .allow : .download)
    }

    func webView(_ webView: WKWebView, navigationAction: WKNavigationAction, didBecome download: WKDownload) { download.delegate = self }
    func webView(_ webView: WKWebView, navigationResponse: WKNavigationResponse, didBecome download: WKDownload) { download.delegate = self }

    // MARK: dialogs (the page uses confirm() before it deletes something)

    private func alert(_ message: String, actions: [UIAlertAction], field: ((UITextField) -> Void)? = nil) {
        let a = UIAlertController(title: nil, message: message, preferredStyle: .alert)
        if let field { a.addTextField(configurationHandler: field) }
        actions.forEach(a.addAction)
        present(a, animated: true)
    }

    func webView(_ webView: WKWebView, runJavaScriptAlertPanelWithMessage message: String, initiatedByFrame frame: WKFrameInfo,
                 completionHandler: @escaping () -> Void) {
        alert(message, actions: [UIAlertAction(title: "OK", style: .default) { _ in completionHandler() }])
    }

    func webView(_ webView: WKWebView, runJavaScriptConfirmPanelWithMessage message: String, initiatedByFrame frame: WKFrameInfo,
                 completionHandler: @escaping (Bool) -> Void) {
        alert(message, actions: [
            UIAlertAction(title: "Cancel", style: .cancel) { _ in completionHandler(false) },
            UIAlertAction(title: "OK", style: .default) { _ in completionHandler(true) },
        ])
    }

    func webView(_ webView: WKWebView, runJavaScriptTextInputPanelWithPrompt prompt: String, defaultText: String?,
                 initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping (String?) -> Void) {
        var field: UITextField?
        alert(prompt, actions: [
            UIAlertAction(title: "Cancel", style: .cancel) { _ in completionHandler(nil) },
            UIAlertAction(title: "OK", style: .default) { _ in completionHandler(field?.text) },
        ]) { f in f.text = defaultText; field = f }
    }

    // MARK: downloads (Export buttons make a file in the page; this hands it to the share sheet)

    func download(_ download: WKDownload, decideDestinationUsing response: URLResponse, suggestedFilename: String,
                  completionHandler: @escaping (URL?) -> Void) {
        let dir = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        let target = dir.appendingPathComponent(suggestedFilename.isEmpty ? "export.json" : suggestedFilename)
        downloadTarget = target
        completionHandler(target)
    }

    func downloadDidFinish(_ download: WKDownload) {
        guard let file = downloadTarget else { return }
        let share = UIActivityViewController(activityItems: [file], applicationActivities: nil)
        share.popoverPresentationController?.sourceView = view
        share.popoverPresentationController?.sourceRect = CGRect(x: view.bounds.midX, y: view.bounds.midY, width: 1, height: 1)
        present(share, animated: true)
    }

    func download(_ download: WKDownload, didFailWithError error: Error, resumeData: Data?) {
        alert("The file could not be saved: \(error.localizedDescription)", actions: [UIAlertAction(title: "OK", style: .default)])
    }
}

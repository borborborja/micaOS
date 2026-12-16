// Apple Silicon launcher. Only the authenticated browser is a settings UI.
// The status item lets the user reopen a closed tab and stop the subprocess.
import AppKit
import Foundation

private enum LaunchIssue: Error { case missing, failed }

private final class LocalPanel {
    let process = Process()
    private let output = Pipe()
    private var shutdown = false

    func launch(probe: URL? = nil) throws {
        let contents = Bundle.main.bundleURL.appendingPathComponent("Contents")
        let helper = contents.appendingPathComponent("Helpers/Mica-Pont-arm64")
        let installer = contents.appendingPathComponent("Resources/Installa-micaOS.html")
        let models = Bundle.main.bundleURL.deletingLastPathComponent().appendingPathComponent("Pont")
        guard FileManager.default.isExecutableFile(atPath: helper.path),
              FileManager.default.fileExists(atPath: installer.path) else { throw LaunchIssue.missing }
        var args = ["--web", "--no-browser", "--installer", installer.path, "--models-root", models.path]
        if let probe { args += ["--home", probe.path] }
        process.executableURL = helper
        process.arguments = args
        process.standardOutput = output
        process.standardInput = FileHandle.nullDevice
        process.standardError = FileHandle.nullDevice
        var env = ProcessInfo.processInfo.environment
        env["PATH"] = "/opt/homebrew/bin:/usr/local/bin:" + (env["PATH"] ?? "/usr/bin:/bin")
        process.environment = env
        try process.run()
    }

    // Only a URL emitted by our signed helper may open in a browser. Keep
    // the random session fragment inside the process, never on disk or in argv.
    func address() throws -> URL {
        var data = Data()
        let input = output.fileHandleForReading
        while data.count < 8192 {
            let block = input.availableData
            if block.isEmpty { break }
            data.append(block)
            for raw in String(decoding: data, as: UTF8.self).split(separator: "\n") {
                let item = String(raw)
                if item.range(of: #"^http://127\.0\.0\.1:[1-9][0-9]{2,4}/mica#[A-Za-z0-9_-]{43}$"#,
                              options: .regularExpression) != nil,
                   let url = URL(string: item), let port = url.port, port <= 65535 { return url }
            }
        }
        throw LaunchIssue.failed
    }

    func stop() {
        guard !shutdown else { return }
        shutdown = true
        if process.isRunning { process.terminate(); process.waitUntilExit() }
    }
}

private final class LaunchDelegate: NSObject, NSApplicationDelegate {
    private let child = LocalPanel()
    private var item: NSStatusItem!
    private var url: URL?
    private var finished = false

    func applicationDidFinishLaunching(_ note: Notification) {
        item = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
        item.button?.image = NSImage(systemSymbolName: "applewatch", accessibilityDescription: "Mica Web")
        item.button?.title = " Mica"
        item.button?.toolTip = "Mica Web · Pont local"
        let menu = NSMenu()
        let open = menu.addItem(withTitle: "Obre Mica Web", action: #selector(reopen), keyEquivalent: "o")
        open.target = self
        menu.addItem(NSMenuItem.separator())
        let quit = menu.addItem(withTitle: "Atura el pont i surt", action: #selector(stop), keyEquivalent: "q")
        quit.target = self
        item.menu = menu
        child.process.terminationHandler = { [weak self] _ in
            DispatchQueue.main.async { self?.fail() }
        }
        do { try child.launch() } catch { fail(); return }
        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            guard let self else { return }
            let result = try? self.child.address()
            DispatchQueue.main.async {
                guard !self.finished else { return }
                guard let result else { self.fail(); return }
                self.url = result
                self.reopen()
            }
        }
    }

    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool {
        reopen()
        return true
    }

    @objc func reopen() {
        guard !finished, let url else { return }
        let workspace = NSWorkspace.shared
        for id in ["com.google.Chrome", "com.microsoft.edgemac"] {
            if let browser = workspace.urlForApplication(withBundleIdentifier: id) {
                let options = NSWorkspace.OpenConfiguration()
                options.activates = true
                workspace.open([url], withApplicationAt: browser, configuration: options) { _, error in
                    if error != nil { DispatchQueue.main.async { _ = NSWorkspace.shared.open(url) } }
                }
                return
            }
        }
        workspace.open(url)
    }

    private func fail() {
        guard !finished else { return }
        finished = true
        let alert = NSAlert()
        alert.messageText = "S’ha aturat el pont de Mica Web"
        alert.informativeText = "Torna a obrir l’aplicació. Si continua fallant, utilitza Obre-Mica-Web.command de la carpeta de micaOS."
        alert.runModal()
        NSApp.terminate(nil)
    }

    @objc func stop() { finished = true; NSApp.terminate(nil) }

    func applicationWillTerminate(_ note: Notification) {
        finished = true
        child.stop()
    }
}

@main
private struct Launcher {
    static func main() {
        if CommandLine.arguments.dropFirst().first == "--check" {
            let panel = LocalPanel()
            let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
            do {
                try panel.launch(probe: folder)
                let url = try panel.address()
                let page = try Data(contentsOf: url)
                guard page.range(of: Data("<title>Mica Web · micaOS</title>".utf8)) != nil else { throw LaunchIssue.failed }
                panel.stop()
                try FileManager.default.removeItem(at: folder)
                print("Mica Web · launch and shutdown OK")
            } catch {
                panel.stop()
                try? FileManager.default.removeItem(at: folder)
                fputs("Mica Web · launcher self-test failed\n", stderr)
                exit(1)
            }
            return
        }
        let app = NSApplication.shared
        let delegate = LaunchDelegate()
        app.setActivationPolicy(.accessory)
        app.delegate = delegate
        withExtendedLifetime(delegate) { app.run() }
    }
}

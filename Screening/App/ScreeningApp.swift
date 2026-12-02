import SwiftUI

@main
struct ScreeningApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate

    var body: some Scene {
        MenuBarExtra {
            MenuContent(settings: .shared, coordinator: .shared)
        } label: {
            MenuBarIcon(coordinator: .shared)
        }
        .menuBarExtraStyle(.menu)
    }
}

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        Nightgrid.registerFonts()
        // Don't grab global hotkeys while hosting unit tests.
        guard ProcessInfo.processInfo.environment["XCTestConfigurationFilePath"] == nil else { return }
        AppCoordinator.shared.start()
        if AppSettings.shared.checksForUpdates { Updater.shared.startAutomaticChecks() }

        // `Screening --edit image.png [--shadow] [--all-tools]` opens the editor on an existing image.
        let args = CommandLine.arguments
        if let flag = args.firstIndex(of: "--edit"), flag + 1 < args.count {
            AppCoordinator.shared.openEditor(fileAt: URL(fileURLWithPath: args[flag + 1]), showsShadow: args.contains("--shadow"),
                                             showsAllTools: args.contains("--all-tools"))
        }
        // `Screening --trigger display` runs a capture action without its hotkey.
        if let flag = args.firstIndex(of: "--trigger"), flag + 1 < args.count,
           let action = CaptureAction(rawValue: args[flag + 1]) {
            AppCoordinator.shared.trigger(action, fromMenu: false)
        }
        if args.contains("--settings") {
            SettingsWindowController.shared.show()
        }
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { false }
}

private struct MenuBarIcon: View {
    let coordinator: AppCoordinator

    var body: some View {
        if AppTheme.isNightgrid {
            if let countdown = coordinator.countdown {
                Text("T-\(countdown)").monospacedDigit().accessibilityLabel("Screening, \(countdown) seconds")
            } else {
                Image(nsImage: Self.nightgridGlyph).accessibilityLabel("Screening")
            }
        } else {
            Image(systemName: coordinator.countdown.map { "\($0).circle.fill" } ?? "camera.viewfinder")
                .accessibilityLabel("Screening")
        }
    }

    /// A hairline frame with a crosshair on two corners: the Nightgrid motif at menu bar size.
    private static let nightgridGlyph: NSImage = {
        let image = NSImage(size: CGSize(width: 18, height: 16), flipped: false) { _ in
            NSColor.black.set()
            let frame = NSBezierPath(rect: CGRect(x: 4.5, y: 3.5, width: 10, height: 9))
            frame.lineWidth = 1
            frame.stroke()
            let marks = NSBezierPath()
            for corner in [CGPoint(x: 2, y: 14), CGPoint(x: 17, y: 1)] {
                marks.move(to: CGPoint(x: corner.x - 2, y: corner.y))
                marks.line(to: CGPoint(x: corner.x + 2, y: corner.y))
                marks.move(to: CGPoint(x: corner.x, y: corner.y - 2))
                marks.line(to: CGPoint(x: corner.x, y: corner.y + 2))
            }
            marks.lineWidth = 1
            marks.stroke()
            NSRect(x: 8.5, y: 7, width: 2, height: 2).fill()
            return true
        }
        image.isTemplate = true
        return image
    }()
}

private struct MenuContent: View {
    let settings: AppSettings
    let coordinator: AppCoordinator

    private var updateTitle: String {
        switch Updater.shared.state {
        case .ready(let version): "Install Screening \(version)…"
        case .downloading(let version): "Downloading Screening \(version)…"
        default: "Check for Updates…"
        }
    }

    var body: some View {
        // Nightgrid indexes the menu like a dossier; the items themselves stay native.
        if AppTheme.isNightgrid {
            Section("01 · Capture") { captureItems }
            Section("02 · Library") { libraryItems }
            Section("03 · System") { systemItems }
        } else {
            captureItems
            Divider()
            libraryItems
            systemItems
            Divider()
            quitItem
        }
    }

    @ViewBuilder
    private var captureItems: some View {
        ForEach(CaptureAction.allCases) { action in
            Button(action.menuTitle, systemImage: action.symbol) {
                AppCoordinator.shared.trigger(action, fromMenu: true)
            }
            .keyboardShortcut(settings.hotKeys[action]?.swiftUIShortcut)
        }
        Menu("Timer") {
            if coordinator.countdown != nil {
                Button("Cancel Timer") { coordinator.cancelTimer() }
            } else {
                ForEach([CaptureAction.area, .window, .display]) { action in
                    Button("\(action.menuTitle) in 5 Seconds") { coordinator.trigger(action, after: 5) }
                }
            }
        }
    }

    @ViewBuilder
    private var libraryItems: some View {
        let recents = settings.recents.filter { FileManager.default.fileExists(atPath: $0.path) }
        if !recents.isEmpty {
            Menu("Recent Screenshots") {
                ForEach(recents, id: \.self) { url in
                    Button(url.deletingPathExtension().lastPathComponent) {
                        // Saved files already carry any shadow, so don't add a second one.
                        coordinator.openEditor(fileAt: url, showsShadow: false)
                    }
                }
            }
        }
        Button("Open Screenshots Folder") {
            try? FileManager.default.createDirectory(at: settings.saveFolder, withIntermediateDirectories: true)
            NSWorkspace.shared.open(settings.saveFolder)
        }
    }

    @ViewBuilder
    private var systemItems: some View {
        Button(updateTitle) { Updater.shared.checkFromMenu() }
        Button("Settings…") { SettingsWindowController.shared.show() }
            .keyboardShortcut(",")
        if AppTheme.isNightgrid { quitItem }
    }

    private var quitItem: some View {
        Button("Quit Screening") { NSApp.terminate(nil) }
            .keyboardShortcut("q")
    }
}

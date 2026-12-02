import SwiftUI

final class SettingsWindowController: NSObject, NSWindowDelegate {
    static let shared = SettingsWindowController()
    private var window: NSWindow?

    func show() {
        if window == nil {
            let hosting = NSHostingController(rootView: SettingsView(settings: .shared, hotKeys: .shared))
            let window = NSWindow(contentViewController: hosting)
            window.title = "Screening Settings"
            window.styleMask = [.titled, .closable]
            window.isReleasedWhenClosed = false
            window.center()
            self.window = window
        }
        applyTheme()
        if let window { AppPresence.show(window) }
    }

    /// Nightgrid runs the window dark on Ink 0, with the title bar part of the page.
    func applyTheme() {
        guard let window else { return }
        let nightgrid = AppTheme.isNightgrid
        window.appearance = nightgrid ? NSAppearance(named: .darkAqua) : nil
        window.backgroundColor = nightgrid ? Nightgrid.AppKit.ink0 : .windowBackgroundColor
        window.titlebarAppearsTransparent = nightgrid
        window.titleVisibility = nightgrid ? .hidden : .visible
    }
}

struct SettingsView: View {
    @Bindable var settings: AppSettings
    let hotKeys: HotKeyManager
    @State private var launchAtLogin = AppSettings.shared.launchesAtLogin

    var body: some View {
        Group {
            if settings.theme == .nightgrid { nightgridBody } else { glassBody }
        }
        .onChange(of: settings.theme) { _, _ in SettingsWindowController.shared.applyTheme() }
    }

    // MARK: Liquid Glass

    private var glassBody: some View {
        Form {
            Section {
                LabeledContent("Save to") {
                    HStack {
                        Text(settings.saveFolder.lastPathComponent)
                            .help(settings.saveFolder.path)
                        Button("Choose…", action: chooseFolder)
                    }
                }
                Picker("After capture", selection: $settings.afterCapture) {
                    ForEach(AfterCapture.allCases) { Text($0.title).tag($0) }
                }
                Toggle("Play capture animation", isOn: $settings.playsAnimation)
                Toggle("Add shadow to screenshots", isOn: $settings.addsShadow)
                Picker("Capture sound", selection: $settings.captureSound) {
                    ForEach(CaptureSound.allCases) { Text($0.title).tag($0) }
                }
                Toggle("Open at login", isOn: $launchAtLogin)
            } footer: {
                Text("Every capture is saved here and copied to the clipboard.")
                    .foregroundStyle(.secondary)
            }

            Section {
                Picker("Theme", selection: $settings.theme) {
                    ForEach(AppTheme.allCases) { Text($0.title).tag($0) }
                }
            } header: {
                Text("Appearance")
            } footer: {
                Text("Nightgrid is a dark dossier look: square hairline frames, mono labels, one red signal.")
                    .foregroundStyle(.secondary)
            }

            Section {
                Toggle("Check for updates automatically", isOn: $settings.checksForUpdates)
                LabeledContent("Version \(Updater.shared.currentVersion)") {
                    Button("Check Now") { Updater.shared.checkFromMenu() }
                }
            } header: {
                Text("Updates")
            } footer: {
                Text("Looks for new releases on GitHub once a day. Nothing about you or your screenshots is sent.")
                    .foregroundStyle(.secondary)
            }

            Section("Keyboard Shortcuts") {
                ForEach(Self.shortcutRows, id: \.action) { recorderRow($0.action, title: $0.title) }
            }

            Section {
                recorderRow(.clipboardOnly, title: "Shortcut")
                Picker("Captures", selection: $settings.clipboardMode) {
                    ForEach(CaptureMode.allCases) { Text($0.title).tag($0) }
                }
            } header: {
                Text("Copy to Clipboard Only")
            } footer: {
                Text("Copies the capture and nothing else. No editor, no file.")
                    .foregroundStyle(.secondary)
            }
        }
        .formStyle(.grouped)
        .frame(width: 460)
        .fixedSize(horizontal: false, vertical: true)
        .modifier(SettingsSideEffects(settings: settings, launchAtLogin: $launchAtLogin))
    }

    private func recorderRow(_ action: CaptureAction, title: String) -> some View {
        LabeledContent {
            HotKeyRecorder(action: action, settings: settings)
        } label: {
            Text(title)
            if hotKeys.failed.contains(action) {
                Text("In use by another app").foregroundStyle(.red)
            }
        }
    }

    private struct ShortcutRow {
        let action: CaptureAction
        let title: String
    }

    private static let shortcutRows = [
        ShortcutRow(action: .area, title: "Selection"), ShortcutRow(action: .window, title: "Window"),
        ShortcutRow(action: .display, title: "Entire Screen"), ShortcutRow(action: .text, title: "Text"),
    ]

    // MARK: Nightgrid

    /// Laid out like the sheet the language comes from: a dossier header, then two columns of indexed sections.
    private var nightgridBody: some View {
        VStack(alignment: .leading, spacing: 28) {
            dossierHeader

            HStack(alignment: .top, spacing: 40) {
                VStack(alignment: .leading, spacing: 26) {
                    section(1, "Capture") {
                        NightgridRow("Save to") {
                            HStack(spacing: 10) {
                                Text(settings.saveFolder.lastPathComponent)
                                    .font(Nightgrid.mono(11))
                                    .foregroundStyle(Nightgrid.paper2)
                                    .lineLimit(1)
                                    .help(settings.saveFolder.path)
                                Button("Choose", action: chooseFolder).buttonStyle(NightgridButtonStyle())
                            }
                        }
                        NightgridRow("After capture") {
                            NightgridPicker(selection: $settings.afterCapture, options: AfterCapture.allCases) { $0.title }
                        }
                        NightgridToggleRow("Play capture animation", isOn: $settings.playsAnimation)
                        NightgridToggleRow("Add shadow to screenshots", isOn: $settings.addsShadow)
                        NightgridRow("Capture sound") {
                            NightgridPicker(selection: $settings.captureSound, options: CaptureSound.allCases) { $0.title }
                        }
                        NightgridToggleRow("Open at login", isOn: $launchAtLogin)
                        footnote("Every capture is saved here and copied to the clipboard.")
                    }
                    section(2, "Appearance") {
                        NightgridRow("Theme") {
                            NightgridPicker(selection: $settings.theme, options: AppTheme.allCases) { $0.title }
                        }
                    }
                }
                .frame(width: 340)

                VStack(alignment: .leading, spacing: 26) {
                    section(3, "Shortcuts") {
                        ForEach(Self.shortcutRows, id: \.action) { nightgridRecorderRow($0.action, title: $0.title) }
                    }
                    section(4, "Clipboard only") {
                        nightgridRecorderRow(.clipboardOnly, title: "Shortcut")
                        NightgridRow("Captures") {
                            NightgridPicker(selection: $settings.clipboardMode, options: CaptureMode.allCases) { $0.title }
                        }
                        footnote("Copies the capture and nothing else. No editor, no file.")
                    }
                    section(5, "Updates") {
                        NightgridToggleRow("Check automatically", isOn: $settings.checksForUpdates)
                        NightgridRow("Version") {
                            HStack(spacing: 10) {
                                Text(Updater.shared.currentVersion)
                                    .font(Nightgrid.mono(11))
                                    .foregroundStyle(Nightgrid.paper2)
                                Button("Check now") { Updater.shared.checkFromMenu() }.buttonStyle(NightgridButtonStyle())
                            }
                        }
                        footnote("Looks for new releases on GitHub once a day. Nothing about you or your screenshots is sent.")
                    }
                }
                .frame(width: 340)
            }
        }
        .padding(.horizontal, 40)
        .padding(.top, 30)
        .padding(.bottom, 34)
        .fixedSize()
        // The page's own corners, like the sheet the language comes from.
        .overlay { Crosshairs(arm: 5).stroke(Nightgrid.rule, lineWidth: 1).padding(14) }
        .background(Nightgrid.ink0)
        .environment(\.colorScheme, .dark)
        .tint(Nightgrid.paper)
        .modifier(SettingsSideEffects(settings: settings, launchAtLogin: $launchAtLogin))
    }

    private func section<Content: View>(_ index: Int, _ title: String,
                                        @ViewBuilder content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            IndexedHeader(index: index, title: title).padding(.bottom, 4)
            content()
        }
    }

    private var dossierHeader: some View {
        HStack(alignment: .bottom, spacing: 24) {
            VStack(alignment: .leading, spacing: 6) {
                HStack(spacing: 14) {
                    CapsLabel("NG-D", color: Nightgrid.paper2)
                    CapsLabel("Screening · Settings")
                }
                Text("Screening")
                    .font(Nightgrid.display(44))
                    .foregroundStyle(Nightgrid.paper)
                Text(statusLine)
                    .font(Nightgrid.status(17))
                    .foregroundStyle(Nightgrid.paper2)
            }
            .fixedSize()
            .layoutPriority(1)
            Spacer(minLength: 0)
            VStack(alignment: .trailing, spacing: 6) {
                Barcode(message: buildCode)
                    .foregroundStyle(Nightgrid.paper2)
                CapsLabel(buildCode, size: 8)
            }
            .padding(.bottom, 6)
        }
    }

    /// One line, in italics, saying what a capture does right now.
    private var statusLine: String {
        let folder = settings.saveFolder.lastPathComponent
        switch settings.afterCapture {
        case .editor: return "Saved to \(folder), then opened for edits."
        case .thumbnail: return "Saved to \(folder), with a thumbnail."
        case .nothing: return "Saved to \(folder), quietly."
        }
    }

    /// Real data for the barcode: product, version and build.
    private var buildCode: String {
        let build = Bundle.main.object(forInfoDictionaryKey: "CFBundleVersion") as? String ?? "0"
        return "SCR-\(Updater.shared.currentVersion)-B\(build)"
    }

    private func footnote(_ text: String) -> some View {
        Text(text)
            .font(.system(size: 11))
            .foregroundStyle(Nightgrid.paper3)
            .fixedSize(horizontal: false, vertical: true)
            .padding(.top, 10)
    }

    private func nightgridRecorderRow(_ action: CaptureAction, title: String) -> some View {
        NightgridRow {
            HStack(spacing: 10) {
                Text(title)
                if hotKeys.failed.contains(action) {
                    CapsLabel("In use", size: 9, color: Nightgrid.signal)
                        .help("Another app already uses this shortcut")
                }
            }
        } content: {
            HotKeyRecorder(action: action, settings: settings)
        }
    }

    // MARK: Shared

    private func chooseFolder() {
        let panel = NSOpenPanel()
        panel.canChooseFiles = false
        panel.canChooseDirectories = true
        panel.canCreateDirectories = true
        panel.directoryURL = settings.saveFolder
        panel.prompt = "Choose"
        NSApp.activate()
        if panel.runModal() == .OK, let url = panel.url {
            settings.saveFolder = url
        }
    }
}

/// What changing a setting does beyond storing it. Shared by both looks.
private struct SettingsSideEffects: ViewModifier {
    let settings: AppSettings
    @Binding var launchAtLogin: Bool

    func body(content: Content) -> some View {
        content
            .onChange(of: settings.captureSound) { _, sound in sound.play() }
            .onChange(of: launchAtLogin) { _, enabled in
                settings.launchesAtLogin = enabled
                launchAtLogin = settings.launchesAtLogin
            }
    }
}

/// A row on the Nightgrid page: body text on the left, the control on the right, a hairline under it.
private struct NightgridRow<Label: View, Content: View>: View {
    let label: Label
    let content: Content

    init(@ViewBuilder label: () -> Label, @ViewBuilder content: () -> Content) {
        self.label = label()
        self.content = content()
    }

    var body: some View {
        HStack(spacing: 12) {
            label
                .font(.system(size: 13))
                .foregroundStyle(Nightgrid.paper)
            Spacer(minLength: 12)
            content
        }
        .frame(minHeight: 40)
        .overlay(alignment: .bottom) { Rectangle().fill(Nightgrid.rule.opacity(0.6)).frame(height: 1) }
    }
}

extension NightgridRow where Label == Text {
    init(_ title: String, @ViewBuilder content: () -> Content) {
        self.init(label: { Text(title) }, content: content)
    }
}

private struct NightgridToggleRow: View {
    let title: String
    @Binding var isOn: Bool

    init(_ title: String, isOn: Binding<Bool>) {
        self.title = title
        _isOn = isOn
    }

    var body: some View {
        Toggle(isOn: $isOn) {
            Text(title)
                .font(.system(size: 13))
                .foregroundStyle(Nightgrid.paper)
        }
        .toggleStyle(NightgridToggleStyle())
        .frame(minHeight: 40)
        .overlay(alignment: .bottom) { Rectangle().fill(Nightgrid.rule.opacity(0.6)).frame(height: 1) }
    }
}

private struct HotKeyRecorder: View {
    let action: CaptureAction
    let settings: AppSettings
    @State private var isRecording = false
    @State private var monitor: Any?

    var body: some View {
        if settings.theme == .nightgrid { nightgridBody } else { glassBody }
    }

    private var glassBody: some View {
        HStack(spacing: 6) {
            Button(action: toggleRecording) {
                Text(label)
                    .monospacedDigit()
                    .frame(minWidth: 84)
            }
            .buttonStyle(.glass)

            if settings.hotKeys[action] != nil, !isRecording {
                Button("Clear", systemImage: "xmark.circle.fill", action: clear)
                    .labelStyle(.iconOnly)
                    .buttonStyle(.plain)
                    .foregroundStyle(.secondary)
            }
        }
        .onDisappear { if isRecording { stop() } }
    }

    /// While recording, the live dot blinks beside the prompt: the one moving thing on the page.
    private var nightgridBody: some View {
        HStack(spacing: 8) {
            if settings.hotKeys[action] != nil, !isRecording {
                Button("Clear", systemImage: "xmark", action: clear)
                    .labelStyle(.iconOnly)
                    .font(.system(size: 9, weight: .regular))
                    .buttonStyle(.plain)
                    .foregroundStyle(Nightgrid.paper3)
            }
            Button(action: toggleRecording) {
                HStack(spacing: 8) {
                    if isRecording { LiveDot() }
                    Text(isRecording ? "TYPE SHORTCUT" : label)
                        .font(Nightgrid.mono(isRecording ? 10 : 12, medium: true))
                        .tracking(isRecording ? 2 : 1)
                        .foregroundStyle(isRecording || settings.hotKeys[action] != nil ? Nightgrid.paper : Nightgrid.paper3)
                }
                .frame(minWidth: 96)
                .padding(.horizontal, 10)
                .frame(height: 26)
                .background(isRecording ? Nightgrid.ink2 : Color.clear)
                .overlay {
                    Rectangle().strokeBorder(isRecording ? Nightgrid.paper2 : Nightgrid.rule, lineWidth: isRecording ? 2 : 1)
                }
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
        }
        .onDisappear { if isRecording { stop() } }
    }

    private var label: String {
        if isRecording { return "Type shortcut" }
        return settings.hotKeys[action]?.displayString ?? "None"
    }

    private func clear() {
        settings.setHotKey(nil, for: action)
        HotKeyManager.shared.register(settings.hotKeys)
    }

    private func toggleRecording() {
        if isRecording { stop() } else { start() }
    }

    private func start() {
        isRecording = true
        HotKeyManager.shared.unregisterAll()
        monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { event in
            let combo = KeyCombo(event: event)
            if combo.hasRequiredModifier || combo.isFunctionKey {
                settings.setHotKey(combo, for: action)
                stop()
            } else if event.keyCode == 53 { // Escape
                stop()
            } else {
                NSSound.beep()
            }
            return nil
        }
    }

    private func stop() {
        if let monitor { NSEvent.removeMonitor(monitor) }
        monitor = nil
        isRecording = false
        HotKeyManager.shared.register(settings.hotKeys)
    }
}

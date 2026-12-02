import SwiftUI

/// How much of the toolbar fits. Groups collapse one at a time as the window narrows.
enum ToolbarLevel: CaseIterable, Comparable {
    case minimal    // Tools and actions are both menus.
    case condensed  // Undo, shadow and the actions share one menu.
    case compact    // Crop's Reset and Apply become icons.
    case full

    /// The narrowest toolbar width this level is guaranteed to fit in.
    var minimumWidth: CGFloat {
        switch self {
        case .minimal: 300
        case .condensed: 584
        case .compact: 762
        case .full: 816
        }
    }

    static func fitting(width: CGFloat) -> ToolbarLevel {
        allCases.last { width >= $0.minimumWidth } ?? .minimal
    }
}

struct EditorToolbar: View {
    let model: EditorModel
    let onCopy: () -> Void
    let onDelete: () -> Void
    let onPin: () -> Void
    let onDone: () -> Void

    @State private var level = ToolbarLevel.full

    var body: some View {
        EditorToolbarContent(model: model, level: level, onCopy: onCopy, onDelete: onDelete, onPin: onPin, onDone: onDone)
            .fixedSize()
            .frame(maxWidth: .infinity)
            .onGeometryChange(for: CGFloat.self) { $0.size.width } action: { width in
                level = ToolbarLevel.fitting(width: width)
            }
            .animation(.smooth(duration: 0.3), value: level)
    }
}

struct EditorToolbarContent: View {
    @Bindable var model: EditorModel
    let level: ToolbarLevel
    let onCopy: () -> Void
    let onDelete: () -> Void
    let onPin: () -> Void
    let onDone: () -> Void

    @Namespace private var selection
    @Namespace private var glass
    @State private var showsStylePopover = false

    private var nightgrid: Bool { AppTheme.isNightgrid }

    var body: some View {
        HStack(spacing: 10) {
                if level == .minimal { toolsMenu } else { tools }

                if model.tool == .crop {
                    cropControls
                } else if model.usesStyle {
                    styleButton
                }

                // Undo, redo and the shadow come out with the rest of the tools.
                if level >= .compact {
                    if model.showsAllTools { history }
                    actions
                } else {
                    moreMenu
                }
                doneButton
        }
        .fixedSize()
        // One set of crosshairs for the whole strip, so the groups don't each sprout four.
        .crosshairCorners(outset: 7, arm: 4, color: nightgrid ? Nightgrid.paper3 : .clear)
        .background { shortcuts }
        .animation(.smooth(duration: 0.25), value: model.tool)
        .animation(.smooth(duration: 0.3), value: model.showsAllTools)
    }

    /// Always present, so the keys keep working while their buttons are collapsed into a menu.
    private var shortcuts: some View {
        ZStack {
            Button("Undo", action: model.undo)
                .keyboardShortcut("z")
                .disabled(!model.canUndo || model.isEditingText)
            Button("Redo", action: model.redo)
                .keyboardShortcut("z", modifiers: [.command, .shift])
                .disabled(!model.canRedo || model.isEditingText)
            // Disabled while typing, so ⌘C reaches the text field instead.
            Button("Copy", action: onCopy)
                .keyboardShortcut("c")
                .disabled(model.isEditingText)
            Button("Done", action: onDone)
                .keyboardShortcut(.return, modifiers: .command)
            Button("Save", action: onDone)
                .keyboardShortcut("s")
            Button("Pin", action: onPin)
                .keyboardShortcut("p")
            if model.tool == .crop {
                Button("Apply", action: model.applyCrop)
                    .keyboardShortcut(.return, modifiers: [])
            }
        }
        .opacity(0)
        .frame(width: 0, height: 0)
        .accessibilityHidden(true)
    }

    // MARK: Tools

    /// The everyday tools always show. The rest slide out of the same strip, so nothing jumps around.
    private var tools: some View {
        HStack(spacing: 2) {
            // The extras line up after the everyday tools, so those never move when the strip grows.
            ForEach(EditorTool.allCases.filter(\.isEveryday)
                    + (model.showsAllTools ? EditorTool.allCases.filter { !$0.isEveryday } : [])) { tool in
                Button {
                    model.choose(tool)
                } label: {
                    Image(systemName: tool.symbol)
                        .fontWeight(nightgrid ? .light : nil)
                        .frame(width: 32, height: 32)
                        .foregroundStyle(toolForeground(selected: model.tool == tool))
                        .background {
                            if model.tool == tool {
                                // Nightgrid marks the active tool by inverting it, not with colour.
                                if nightgrid {
                                    Rectangle()
                                        .fill(Nightgrid.paper)
                                        .matchedGeometryEffect(id: "tool", in: selection)
                                } else {
                                    Circle()
                                        .fill(Color.accentColor)
                                        .matchedGeometryEffect(id: "tool", in: selection)
                                }
                            }
                        }
                        .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .help("\(tool.title) (\(String(tool.shortcut).uppercased()))")
                .accessibilityLabel(tool.title)
            }

            separator.padding(.horizontal, 3)

            Button {
                model.setShowsAllTools(!model.showsAllTools)
            } label: {
                Image(systemName: model.showsAllTools ? "chevron.backward" : "ellipsis")
                    .fontWeight(nightgrid ? .light : nil)
                    .foregroundStyle(nightgrid ? Nightgrid.paper2 : Color.primary)
                    .frame(width: 32, height: 32)
                    .contentShape(Circle())
                    .contentTransition(.symbolEffect(.replace))
            }
            .buttonStyle(.plain)
            .help(model.showsAllTools ? "Fewer Tools" : "More Tools: steps, highlight, blur, undo and shadow")
            .accessibilityLabel(model.showsAllTools ? "Fewer Tools" : "More Tools")
        }
        .padding(4)
        .toolbarSurface()
    }

    private var toolsMenu: some View {
        Menu {
            ForEach(EditorTool.allCases) { tool in
                Button {
                    model.choose(tool)
                } label: {
                    if model.tool == tool {
                        Label(tool.title, systemImage: "checkmark")
                    } else {
                        Text(tool.title)
                    }
                }
            }
        } label: {
            menuLabel(Image(systemName: model.tool.symbol))
        }
        .menuStyle(.button)
        .menuIndicator(.hidden)
        .buttonStyle(.plain)
        .fixedSize()
        .toolbarSurface()
        .help("Tool: \(model.tool.title)")
        .accessibilityLabel("Tool")
        .accessibilityValue(model.tool.title)
    }

    // MARK: Style

    private var styleButton: some View {
        Button {
            showsStylePopover.toggle()
        } label: {
            swatch(model.color, size: nightgrid ? 16 : 20)
                .frame(width: 40, height: 40)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .toolbarSurface()
        .help("Color and Size")
        .accessibilityLabel("Color and Size")
        .popover(isPresented: $showsStylePopover, arrowEdge: .top) {
            HStack(spacing: 6) {
                swatches
                separator.padding(.horizontal, 2)
                sizes
            }
            .padding(.horizontal, 12)
            .padding(.vertical, 8)
            .modifier(NightgridPopover(isOn: nightgrid))
        }
    }

    private var swatches: some View {
        ForEach(AnnotationColor.allCases) { color in
            Button {
                model.color = color
            } label: {
                swatch(color, size: nightgrid ? 16 : 18)
                    .padding(nightgrid ? 3 : 2)
                    .overlay {
                        if model.color == color {
                            if nightgrid {
                                Rectangle().strokeBorder(Nightgrid.paper, lineWidth: 1)
                            } else {
                                Circle().strokeBorder(Color.primary, lineWidth: 1.5)
                            }
                        }
                    }
            }
            .buttonStyle(.plain)
            .accessibilityLabel(color.rawValue.capitalized)
        }
    }

    private var sizes: some View {
        ForEach(StrokeSize.allCases) { size in
            Button {
                model.setSize(size)
            } label: {
                Group {
                    if nightgrid {
                        Rectangle().fill(model.size == size ? Nightgrid.paper : Nightgrid.paper3)
                    } else {
                        Circle().fill(model.size == size ? Color.primary : Color.secondary.opacity(0.6))
                    }
                }
                    .frame(width: size.points + 3, height: size.points + 3)
                    .frame(width: 20, height: 28)
                    .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .accessibilityLabel("Size \(size.points)")
        }
    }

    // MARK: Crop

    @ViewBuilder
    private var cropControls: some View {
        if level == .full {
            HStack(spacing: 0) {
                Button { model.resetCrop() } label: { cropLabel("Reset", prominent: false) }
                    .disabled(model.draftCrop == nil)
                    .padding(.horizontal, 14)
                    .frame(height: 40)
                separator
                Button { model.applyCrop() } label: { cropLabel("Apply", prominent: true) }
                    .padding(.horizontal, 14)
                    .frame(height: 40)
            }
            .buttonStyle(.plain)
            .toolbarSurface()
        } else {
            HStack(spacing: 2) {
                iconButton("arrow.counterclockwise", "Reset Crop") { model.resetCrop() }
                    .disabled(model.draftCrop == nil)
                iconButton("checkmark", "Apply Crop") { model.applyCrop() }
            }
            .padding(4)
            .toolbarSurface()
        }
    }

    @ViewBuilder
    private func cropLabel(_ title: String, prominent: Bool) -> some View {
        if nightgrid {
            CapsLabel(title, size: 10, color: prominent ? Nightgrid.paper : Nightgrid.paper2, medium: true)
        } else {
            Text(title).fontWeight(prominent ? .semibold : nil)
        }
    }

    // MARK: History and actions

    private var history: some View {
        HStack(spacing: 2) {
            iconButton("arrow.uturn.backward", "Undo", action: model.undo)
                .disabled(!model.canUndo || model.isEditingText)
            iconButton("arrow.uturn.forward", "Redo", action: model.redo)
                .disabled(!model.canRedo || model.isEditingText)
            Button(action: model.toggleShadow) {
                shadowGlyph
                    .frame(width: 32, height: 32)
                    .foregroundStyle(toolForeground(selected: model.showsShadow))
                    .background {
                        if model.showsShadow {
                            if nightgrid { Rectangle().fill(Nightgrid.paper) } else { Circle().fill(Color.accentColor) }
                        }
                    }
                    .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .help(model.showsShadow ? "Remove Shadow (S)" : "Add Shadow (S)")
            .accessibilityLabel("Shadow")
            .accessibilityValue(model.showsShadow ? "On" : "Off")

        }
        .padding(4)
        .toolbarSurface()
    }

    private var actions: some View {
        HStack(spacing: 2) {
            iconButton("pin", "Pin to Screen (⌘P)", action: onPin)
            iconButton("doc.on.doc", "Copy (⌘C)", action: onCopy)
            iconButton("trash", "Delete Screenshot", action: onDelete)
        }
        .padding(4)
        .toolbarSurface()
    }

    private var moreMenu: some View {
        Menu {
            Button("Undo", systemImage: "arrow.uturn.backward", action: model.undo)
                .disabled(!model.canUndo || model.isEditingText)
            Button("Redo", systemImage: "arrow.uturn.forward", action: model.redo)
                .disabled(!model.canRedo || model.isEditingText)
            Divider()
            Button(model.showsShadow ? "Remove Shadow" : "Add Shadow", action: model.toggleShadow)
            Button("Pin to Screen", systemImage: "pin", action: onPin)
            Button("Copy", systemImage: "doc.on.doc", action: onCopy)
            Divider()
            Button("Delete Screenshot", systemImage: "trash", role: .destructive, action: onDelete)
        } label: {
            menuLabel(Image(systemName: "ellipsis"))
        }
        .menuStyle(.button)
        .menuIndicator(.hidden)
        .buttonStyle(.plain)
        .fixedSize()
        .toolbarSurface()
        .help("More")
        .accessibilityLabel("More")
    }

    private func menuLabel(_ image: Image) -> some View {
        image
            .fontWeight(nightgrid ? .light : nil)
            .foregroundStyle(nightgrid ? Nightgrid.paper : Color.primary)
            .frame(width: 40, height: 40)
            .contentShape(Circle())
    }

    /// SF Symbols' "shadow" is a text-formatting glyph, so draw a card casting a shadow instead.
    private var shadowGlyph: some View {
        let radius: CGFloat = nightgrid ? 0 : 3
        return ZStack {
            RoundedRectangle(cornerRadius: radius)
                .opacity(0.4)
                .frame(width: 13, height: 11)
                .offset(x: 2, y: 3)
            RoundedRectangle(cornerRadius: radius)
                .frame(width: 13, height: 11)
                .offset(x: -1, y: -1)
        }
    }

    /// In Nightgrid, Done is the toolbar's one Signal-red mark.
    @ViewBuilder
    private var doneButton: some View {
        if nightgrid {
            Button(action: onDone) {
                CapsLabel("Done", size: 11, color: Nightgrid.paper, medium: true)
                    .padding(.horizontal, 18)
                    .frame(height: 40)
                    .background(Nightgrid.signal)
                    .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .help("Done (⌘↩)")
        } else {
            Button("Done", action: onDone)
                .buttonStyle(.glassProminent)
                .controlSize(.large)
        }
    }

    private func toolForeground(selected: Bool) -> Color {
        if nightgrid { return selected ? Nightgrid.ink0 : Nightgrid.paper }
        return selected ? Color.white : Color.primary
    }

    @ViewBuilder
    private var separator: some View {
        if nightgrid {
            Rectangle().fill(Nightgrid.rule).frame(width: 1, height: 18)
        } else {
            Divider().frame(height: 18)
        }
    }

    @ViewBuilder
    private func swatch(_ color: AnnotationColor, size: CGFloat) -> some View {
        if nightgrid {
            Rectangle()
                .fill(Color(nsColor: color.nsColor))
                .overlay { Rectangle().strokeBorder(Nightgrid.rule, lineWidth: 1) }
                .frame(width: size, height: size)
        } else {
            Circle()
                .fill(Color(nsColor: color.nsColor))
                .overlay { Circle().strokeBorder(.primary.opacity(0.2), lineWidth: 0.5) }
                .frame(width: size, height: size)
        }
    }

    private func iconButton(_ symbol: String, _ title: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: symbol)
                .fontWeight(nightgrid ? .light : nil)
                .foregroundStyle(nightgrid ? Nightgrid.paper : Color.primary)
                .frame(width: 32, height: 32)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .help(title)
        .accessibilityLabel(title)
    }
}

/// Liquid Glass that samples the desktop behind the window. SwiftUI's glass only refracts the window's
/// own content, and the editor window is see-through, so that glass would come out flat.
private struct DesktopGlass: NSViewRepresentable {
    let cornerRadius: CGFloat

    func makeNSView(context: Context) -> NSGlassEffectView {
        let view = NSGlassEffectView()
        view.style = .regular
        view.cornerRadius = cornerRadius
        return view
    }

    func updateNSView(_ view: NSGlassEffectView, context: Context) {
        view.cornerRadius = cornerRadius
    }
}

/// The colour and size popover on Ink 0, dark, in Nightgrid. Untouched otherwise.
private struct NightgridPopover: ViewModifier {
    let isOn: Bool

    func body(content: Content) -> some View {
        if isOn {
            content
                .presentationBackground(Nightgrid.ink0)
                .environment(\.colorScheme, .dark)
        } else {
            content
        }
    }
}

extension View {
    /// The theme's surface for a toolbar group: glass, or a Nightgrid hairline panel.
    @ViewBuilder
    func toolbarSurface() -> some View {
        if AppTheme.isNightgrid {
            hairlinePanel()
        } else {
            desktopGlass()
        }
    }

    /// A capsule, or a circle for a square view, of glass behind the content.
    func desktopGlass() -> some View {
        background {
            GeometryReader { geometry in
                DesktopGlass(cornerRadius: min(geometry.size.width, geometry.size.height) / 2)
            }
        }
    }
}

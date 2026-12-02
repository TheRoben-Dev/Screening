import SwiftUI

/// Takes clicks without first activating the app, and optionally drags its window.
private final class FloatingHostingView<Content: View>: NSHostingView<Content> {
    var movesWindow = false
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    override var mouseDownCanMoveWindow: Bool { movesWindow }
}

private func makeFloatingPanel(size: CGSize) -> NSPanel {
    let panel = NSPanel(contentRect: CGRect(origin: .zero, size: size),
                        styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
    panel.isOpaque = false
    panel.backgroundColor = .clear
    panel.isReleasedWhenClosed = false
    panel.animationBehavior = .none
    panel.hidesOnDeactivate = false
    panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .ignoresCycle]
    return panel
}

private var screenUnderMouse: NSScreen? {
    let mouse = NSEvent.mouseLocation
    return NSScreen.screens.first { $0.frame.contains(mouse) } ?? NSScreen.main
}

// MARK: Thumbnail

/// The small preview in the corner after a capture: click to edit, drag into any app.
final class ThumbnailPanel {
    private static var current: ThumbnailPanel?

    static func show(output: CGImage, shot: Screenshot, url: URL, showsShadow: Bool) {
        dismiss()
        let thumbnail = ThumbnailPanel(output: output, shot: shot, url: url, showsShadow: showsShadow)
        current = thumbnail
        thumbnail.present()
    }

    static func dismiss() {
        current?.panel.orderOut(nil)
        current?.dismissTask?.cancel()
        current = nil
    }

    private let panel: NSPanel
    private var dismissTask: Task<Void, Never>?

    private init(output: CGImage, shot: Screenshot, url: URL, showsShadow: Bool) {
        let longest: CGFloat = 220
        // Previews the shot without its shadow, which would only shrink it. The file keeps it.
        let preview = shot.image
        let ratio = min(longest / CGFloat(preview.width), longest / CGFloat(preview.height))
        let size = CGSize(width: max(CGFloat(preview.width) * ratio, 90) + 16,
                          height: max(CGFloat(preview.height) * ratio, 60) + 16)
        panel = makeFloatingPanel(size: size)
        panel.level = .statusBar
        panel.hasShadow = false

        let content = ThumbnailView(
            image: NSImage(cgImage: preview, size: .zero),
            url: url,
            onOpen: {
                Self.dismiss()
                EditorWindowController.open(shot, savedAt: url, showsShadow: showsShadow)
            },
            onPin: {
                Self.dismiss()
                PinnedImage.pin(shot.image, scale: shot.scale)
            },
            onClose: { Self.dismiss() },
            onHover: { [weak self] hovering in
                if hovering { self?.dismissTask?.cancel() } else { self?.scheduleDismiss() }
            })
        panel.contentView = FloatingHostingView(rootView: content)
    }

    private func present() {
        let visible = (screenUnderMouse ?? NSScreen.screens[0]).visibleFrame
        let size = panel.frame.size
        let origin = CGPoint(x: visible.maxX - size.width - 16, y: visible.minY + 16)
        let target = CGRect(origin: origin, size: size)
        panel.setFrame(target.offsetBy(dx: 40, dy: 0), display: false)
        panel.alphaValue = 0
        panel.orderFrontRegardless()
        NSAnimationContext.runAnimationGroup { context in
            context.duration = 0.28
            context.timingFunction = CAMediaTimingFunction(name: .easeOut)
            panel.animator().setFrame(target, display: true)
            panel.animator().alphaValue = 1
        }
        scheduleDismiss()
    }

    private func scheduleDismiss() {
        dismissTask?.cancel()
        dismissTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(6))
            guard !Task.isCancelled, let self, Self.current === self else { return }
            Self.dismiss()
        }
    }
}

private struct ThumbnailView: View {
    let image: NSImage
    let url: URL
    let onOpen: () -> Void
    let onPin: () -> Void
    let onClose: () -> Void
    let onHover: (Bool) -> Void
    @State private var isHovering = false

    var body: some View {
        Image(nsImage: image)
            .resizable()
            .scaledToFit()
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .padding(8)
            .modifier(ThumbnailSurface())
            .onTapGesture(perform: onOpen)
            .onDrag { NSItemProvider(contentsOf: url) ?? NSItemProvider() }
            .overlay(alignment: .topTrailing) {
                if isHovering {
                    HStack(spacing: 4) {
                        floatingButton("pin.fill", "Pin to Screen", action: onPin)
                        floatingButton("xmark", "Close", action: onClose)
                    }
                    .padding(6)
                }
            }
            .help("Click to edit, or drag into another app")
            .onHover { hovering in
                isHovering = hovering
                onHover(hovering)
            }
    }
}

/// Glass with rounded corners, or in Nightgrid a square Ink 0 mat with a hairline and corner crosshairs,
/// drawn inside the panel's edge so nothing is clipped.
private struct ThumbnailSurface: ViewModifier {
    func body(content: Content) -> some View {
        if AppTheme.isNightgrid {
            content
                .background { HairlinePanel(opacity: 1).padding(4) }
                .overlay { Crosshairs(arm: 4).stroke(Nightgrid.paper3, lineWidth: 1).padding(4).allowsHitTesting(false) }
                .contentShape(Rectangle())
        } else {
            content
                .glassEffect(.regular, in: RoundedRectangle(cornerRadius: 16))
                .contentShape(RoundedRectangle(cornerRadius: 16))
        }
    }
}

@ViewBuilder
private func floatingButton(_ symbol: String, _ title: String, action: @escaping () -> Void) -> some View {
    if AppTheme.isNightgrid {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: 9, weight: .regular))
                .foregroundStyle(Nightgrid.paper)
                .frame(width: 22, height: 22)
                .background(Nightgrid.ink0)
                .overlay { Rectangle().strokeBorder(Nightgrid.rule, lineWidth: 1) }
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .help(title)
        .accessibilityLabel(title)
    } else {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: 10, weight: .bold))
                .frame(width: 22, height: 22)
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
        .glassEffect(.regular.interactive(), in: .circle)
        .help(title)
        .accessibilityLabel(title)
    }
}

// MARK: Pin

/// A screenshot floating above everything, for reference while working. Drag to move.
final class PinnedImage {
    private static var pinned: [PinnedImage] = []

    static func pin(_ image: CGImage, scale: CGFloat) {
        let item = PinnedImage(image: image, scale: scale)
        pinned.append(item)
        item.panel.orderFrontRegardless()
    }

    private let panel: NSPanel

    private init(image: CGImage, scale: CGFloat) {
        let visible = (screenUnderMouse ?? NSScreen.screens[0]).visibleFrame
        let natural = CGSize(width: CGFloat(image.width) / scale, height: CGFloat(image.height) / scale)
        let fit = min(1, visible.width * 0.6 / natural.width, visible.height * 0.6 / natural.height)
        let size = CGSize(width: natural.width * fit, height: natural.height * fit)

        panel = makeFloatingPanel(size: size)
        panel.level = .floating
        // Nightgrid replaces the shadow with a hairline frame.
        panel.hasShadow = !AppTheme.isNightgrid
        panel.isMovableByWindowBackground = true
        panel.setFrameOrigin(CGPoint(x: visible.midX - size.width / 2, y: visible.midY - size.height / 2))

        let content = PinnedView(
            image: NSImage(cgImage: image, size: size),
            onCopy: { Task { try? await Clipboard.copy(image) } },
            onClose: { [weak self] in self?.close() })
        let hosting = FloatingHostingView(rootView: content)
        hosting.movesWindow = true
        panel.contentView = hosting
    }

    private func close() {
        panel.orderOut(nil)
        Self.pinned.removeAll { $0 === self }
    }
}

private struct PinnedView: View {
    let image: NSImage
    let onCopy: () -> Void
    let onClose: () -> Void
    @State private var isHovering = false

    var body: some View {
        Image(nsImage: image)
            .resizable()
            .overlay {
                if AppTheme.isNightgrid {
                    Rectangle().strokeBorder(Nightgrid.rule, lineWidth: 1).allowsHitTesting(false)
                }
            }
            .overlay(alignment: .topLeading) {
                if isHovering {
                    floatingButton("xmark", "Unpin", action: onClose).padding(6)
                }
            }
            .onHover { isHovering = $0 }
            .contextMenu {
                Button("Copy", action: onCopy)
                Button("Unpin", action: onClose)
            }
    }
}

// MARK: Message

/// A brief glass message for captures that otherwise leave nothing to see.
enum GlassMessage {
    private static var panel: NSPanel?

    static func show(_ text: String) {
        panel?.orderOut(nil)
        let hosting = NSHostingView(rootView: MessageLabel(text: text))
        let size = hosting.fittingSize
        let new = makeFloatingPanel(size: size)
        new.level = .statusBar
        new.hasShadow = false
        new.ignoresMouseEvents = true
        new.contentView = hosting
        let visible = (screenUnderMouse ?? NSScreen.screens[0]).visibleFrame
        new.setFrameOrigin(CGPoint(x: visible.midX - size.width / 2, y: visible.minY + 60))
        new.orderFrontRegardless()
        panel = new
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.6) {
            guard panel === new else { return }
            new.orderOut(nil)
            panel = nil
        }
    }
}

private struct MessageLabel: View {
    let text: String

    var body: some View {
        if AppTheme.isNightgrid {
            // A dossier slip: red square for "now", the message in mono caps, crosshairs on the corners.
            HStack(spacing: 12) {
                LiveDot(size: 6, blinks: false)
                CapsLabel(text, size: 11, color: Nightgrid.paper, medium: true)
            }
            .padding(.horizontal, 18)
            .padding(.vertical, 12)
            .hairlinePanel(opacity: 1)
            .crosshairCorners(outset: 5, arm: 4)
            .fixedSize()
            .padding(12)
        } else {
            Text(text)
                .font(.system(size: 14, weight: .medium))
                .padding(.horizontal, 20)
                .padding(.vertical, 12)
                .glassEffect(.regular, in: .capsule)
                .fixedSize()
                .padding(8)
        }
    }
}

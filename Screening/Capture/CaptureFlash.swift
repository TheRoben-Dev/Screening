import SwiftUI

/// The frozen screen a capture came from. Bending light needs real pixels to bend.
struct Backdrop {
    let image: CGImage
    /// The screen's frame in global AppKit coordinates.
    let frame: CGRect
    let scale: CGFloat
}

/// Confirms a capture by disturbing the screen like the surface of a liquid around its border.
final class CaptureFlash {
    private static var current: CaptureFlash?
    private static let duration: TimeInterval = 1.25
    /// Long enough for the waves to clear, so a window opening next isn't drawn over.
    static let settleTime: Duration = .milliseconds(700)

    @discardableResult
    static func play(around rect: CGRect, cornerRadius: CGFloat, backdrop: Backdrop) -> NSPanel {
        cancel()
        let flash = CaptureFlash(rect: rect, cornerRadius: cornerRadius, backdrop: backdrop)
        current = flash
        flash.panel.orderFrontRegardless()
        DispatchQueue.main.asyncAfter(deadline: .now() + duration) { [weak flash] in
            guard let flash, current === flash else { return }
            cancel()
        }
        return flash.panel
    }

    static func cancel() {
        current?.panel.orderOut(nil)
        current = nil
    }

    private let panel: NSPanel

    private init(rect: CGRect, cornerRadius: CGFloat, backdrop: Backdrop) {
        panel = NSPanel(contentRect: backdrop.frame, styleMask: [.borderless, .nonactivatingPanel],
                        backing: .buffered, defer: false)
        panel.level = .screenSaver
        panel.isOpaque = false
        panel.backgroundColor = .clear
        panel.hasShadow = false
        panel.ignoresMouseEvents = true
        panel.animationBehavior = .none
        panel.isReleasedWhenClosed = false
        panel.sharingType = .none // Never appears in a capture taken while it plays.
        panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .stationary, .ignoresCycle]
        panel.setFrame(backdrop.frame, display: false)

        // The shader works top-down, in the screen's own points.
        let local = CGRect(x: rect.minX - backdrop.frame.minX, y: backdrop.frame.maxY - rect.maxY,
                           width: rect.width, height: rect.height)
        let reducesMotion = NSWorkspace.shared.accessibilityDisplayShouldReduceMotion
        let mouse = NSEvent.mouseLocation
        let origin = CGPoint(x: mouse.x - backdrop.frame.minX, y: backdrop.frame.maxY - mouse.y)
        if AppTheme.isNightgrid {
            // Light, on record: the capture is stamped, not splashed.
            let pixels = CGSize(width: rect.width * backdrop.scale, height: rect.height * backdrop.scale)
            panel.contentView = NSHostingView(rootView: NightgridStamp(size: backdrop.frame.size, rect: local, pixels: pixels))
        } else if !reducesMotion, let view = RefractionView(backdrop: backdrop, rect: local, origin: origin, radius: cornerRadius) {
            panel.contentView = view
        } else {
            // No moving waves, just a brief soft brightening of the capture.
            panel.contentView = NSHostingView(rootView: SoftFlash(size: backdrop.frame.size, rect: local, radius: cornerRadius))
        }
    }
}

private struct SoftFlash: View {
    let size: CGSize
    let rect: CGRect
    let radius: CGFloat
    @State private var isVisible = true

    var body: some View {
        RoundedRectangle(cornerRadius: radius)
            .fill(.white.opacity(isVisible ? 0.22 : 0))
            .frame(width: rect.width, height: rect.height)
            .position(x: rect.midX, y: rect.midY)
            .frame(width: size.width, height: size.height)
            .onAppear {
                withAnimation(.easeOut(duration: 0.45)) { isVisible = false }
            }
    }
}

/// Nightgrid's capture confirmation: one step of light on the capture, then a hairline frame with crosshair
/// corners and a slip that logs what was taken and when, held until the panel goes. No easing, no waves.
private struct NightgridStamp: View {
    let size: CGSize
    let rect: CGRect
    let pixels: CGSize
    @State private var isLit = true

    private static let time: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "HH:mm:ss"
        return formatter
    }()

    var body: some View {
        ZStack(alignment: .topLeading) {
            Rectangle()
                .fill(Nightgrid.paper.opacity(isLit ? 0.16 : 0))
                .overlay { Rectangle().strokeBorder(Nightgrid.paper, lineWidth: 1) }
                .frame(width: rect.width, height: rect.height)
                .crosshairCorners(outset: 8, arm: 5, color: Nightgrid.paper)
                .offset(x: rect.minX, y: rect.minY)

            slip.offset(x: min(rect.minX, max(size.width - 400, 8)), y: slipY)
        }
        .frame(width: size.width, height: size.height, alignment: .topLeading)
        .task {
            try? await Task.sleep(for: .milliseconds(90))
            isLit = false // A step, not a fade.
        }
    }

    private var slip: some View {
        HStack(spacing: 10) {
            Rectangle().fill(Nightgrid.signal).frame(width: 6, height: 6)
            CapsLabel("Captured", size: 10, color: Nightgrid.paper, medium: true)
            CapsLabel("\(Int(pixels.width)) × \(Int(pixels.height))", size: 10, color: Nightgrid.paper2)
            CapsLabel(Self.time.string(from: .now), size: 10, color: Nightgrid.paper2)
        }
        .padding(.horizontal, 10)
        .frame(height: 26)
        .hairlinePanel(opacity: 1)
        .fixedSize()
    }

    /// Under the capture, or inside its bottom edge when the capture reaches the bottom of the screen.
    private var slipY: CGFloat {
        let below = rect.maxY + 16
        return below + 26 <= size.height - 8 ? below : max(rect.maxY - 26 - 12, 8)
    }
}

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
            // The dot-matrix sweep starts under the pointer, or the nearest point of the capture to it.
            let start = CGPoint(x: min(max(origin.x, local.minX), local.maxX - 1),
                                y: min(max(origin.y, local.minY), local.maxY - 1))
            let field = reducesMotion ? nil : DotField(backdrop: backdrop, rect: local)
            panel.contentView = NSHostingView(rootView: NightgridStamp(size: backdrop.frame.size, rect: local, pixels: pixels,
                                                                       origin: start, field: field))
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
/// The brightness of the frozen screen under a capture, one value per dot.
struct DotField {
    static let cell: CGFloat = 9
    let columns: Int
    let rows: Int
    let luma: [Float]

    init?(backdrop: Backdrop, rect: CGRect) {
        columns = max(1, Int((rect.width / Self.cell).rounded(.up)))
        rows = max(1, Int((rect.height / Self.cell).rounded(.up)))
        let scale = backdrop.scale
        let source = CGRect(x: rect.minX * scale, y: rect.minY * scale, width: rect.width * scale, height: rect.height * scale)
            .integral.intersection(CGRect(x: 0, y: 0, width: backdrop.image.width, height: backdrop.image.height))
        guard !source.isEmpty, let crop = backdrop.image.cropping(to: source),
              let context = CGContext(data: nil, width: columns, height: rows, bitsPerComponent: 8, bytesPerRow: columns,
                                      space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue)
        else { return nil }
        context.interpolationQuality = .medium
        context.draw(crop, in: CGRect(x: 0, y: 0, width: columns, height: rows))
        guard let data = context.data else { return nil }
        let bytes = data.bindMemory(to: UInt8.self, capacity: columns * rows)
        // CGContext rows run bottom-up; flip them so row 0 is the top of the capture.
        var values = [Float](repeating: 0, count: columns * rows)
        for row in 0..<rows {
            for column in 0..<columns {
                values[row * columns + column] = Float(bytes[(rows - 1 - row) * columns + column]) / 255
            }
        }
        luma = values
    }
}

/// Nightgrid's capture confirmation: the capture turns to a dot matrix. A band of square dots, each sized
/// by the brightness under it, sweeps out from the pointer in 24 fps steps and leaves the screen as it was;
/// where it started is the one Signal-red mark. A hairline frame with crosshair corners holds the capture,
/// and a slip logs what was taken and when. With reduced motion, only the frame and slip show.
private struct NightgridStamp: View {
    let size: CGSize
    let rect: CGRect
    let pixels: CGSize
    let origin: CGPoint
    let field: DotField?
    @State private var start = Date()

    private static let fps: Double = 24
    private static let inMs: Double = 380       // The leading edge reaches the farthest corner
    private static let outStartMs: Double = 140 // The trailing edge sets off
    private static let sweepEndMs: Double = 600 // and reaches the farthest corner

    private static let time: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "HH:mm:ss"
        return formatter
    }()

    var body: some View {
        TimelineView(.periodic(from: start, by: 1 / Self.fps)) { context in
            // Time moves in whole frames, so the sweep steps rather than glides.
            let elapsed = (context.date.timeIntervalSince(start) * Self.fps).rounded(.down) / Self.fps * 1000
            ZStack(alignment: .topLeading) {
                if let field, elapsed < Self.sweepEndMs {
                    Canvas { canvas, _ in drawDots(field, at: elapsed, in: canvas) }
                        .frame(width: size.width, height: size.height)
                }
                Rectangle()
                    .strokeBorder(Nightgrid.paper, lineWidth: 1)
                    .frame(width: rect.width, height: rect.height)
                    .crosshairCorners(outset: 8, arm: 5, color: Nightgrid.paper)
                    .offset(x: rect.minX, y: rect.minY)

                if field == nil || elapsed >= Self.sweepEndMs - 120 {
                    slip.offset(x: min(rect.minX, max(size.width - 400, 8)), y: slipY)
                }
            }
            .frame(width: size.width, height: size.height, alignment: .topLeading)
        }
    }

    private func drawDots(_ field: DotField, at t: Double, in canvas: GraphicsContext) {
        let cell = DotField.cell
        let far = hypot(max(origin.x - rect.minX, rect.maxX - origin.x), max(origin.y - rect.minY, rect.maxY - origin.y)) + cell
        let lead = min(1, t / Self.inMs) * far
        let trail = min(max((t - Self.outStartMs) / (Self.sweepEndMs - Self.outStartMs), 0), 1) * far
        var ground = Path(), dots = Path()
        for row in 0..<field.rows {
            for column in 0..<field.columns {
                let box = CGRect(x: rect.minX + CGFloat(column) * cell, y: rect.minY + CGFloat(row) * cell,
                                 width: cell, height: cell)
                let d = hypot(box.midX - origin.x, box.midY - origin.y)
                guard d <= lead, d > trail else { continue }
                ground.addRect(box)
                // The leading edge is the beam: full dots. Behind it, dots take the brightness of the screen.
                let edge = lead - d < cell * 2.2 && lead < far
                let level = edge ? 1 : 0.18 + 0.72 * CGFloat(field.luma[row * field.columns + column])
                let side = max(1, ((cell - 2) * level).rounded())
                dots.addRect(CGRect(x: box.midX - side / 2, y: box.midY - side / 2, width: side, height: side))
            }
        }
        var clipped = canvas
        clipped.clip(to: Path(rect))
        clipped.fill(ground, with: .color(Nightgrid.ink0.opacity(0.88)))
        clipped.fill(dots, with: .color(Nightgrid.paper))
        // Where the sweep started stays marked in red until it ends.
        let column = CGFloat(Int((origin.x - rect.minX) / cell)), row = CGFloat(Int((origin.y - rect.minY) / cell))
        let mark = CGRect(x: rect.minX + column * cell, y: rect.minY + row * cell, width: cell, height: cell)
        clipped.fill(Path(mark), with: .color(Nightgrid.ink0))
        clipped.fill(Path(mark.insetBy(dx: 1, dy: 1)), with: .color(Nightgrid.signal))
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

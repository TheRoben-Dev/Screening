import SwiftUI
import CoreImage.CIFilterBuiltins

/// The app's look. Liquid Glass is the default; Nightgrid is the dossier look: near-black, square,
/// hairline frames with crosshair corners, mono caps labels and at most three red marks in view.
enum AppTheme: String, CaseIterable, Identifiable {
    case liquidGlass, nightgrid

    var id: String { rawValue }

    var title: String {
        switch self {
        case .liquidGlass: "Liquid Glass"
        case .nightgrid: "Nightgrid"
        }
    }

    /// Read inside a view's body, so the view follows a theme change right away.
    static var current: AppTheme { AppSettings.shared.theme }
    static var isNightgrid: Bool { current == .nightgrid }
}

enum Nightgrid {
    // MARK: Palette. Neutrals lead; Signal red is for one to three marks per view, never decoration.

    static let ink0 = Color(hex: 0x050506)   // Ground
    static let ink2 = Color(hex: 0x131316)   // Raised, selected row
    static let rule = Color(hex: 0x3A3A40)   // Frames, hairlines
    static let paper3 = Color(hex: 0x5E5C58) // Labels
    static let paper2 = Color(hex: 0x9A9893) // Secondary text
    static let paper = Color(hex: 0xECEAE5)  // Text, inverted active
    static let signal = Color(hex: 0xE3263C)

    enum AppKit {
        static let ink0 = NSColor(hex: 0x050506)
        static let rule = NSColor(hex: 0x3A3A40)
        static let paper3 = NSColor(hex: 0x5E5C58)
        static let paper = NSColor(hex: 0xECEAE5)
        static let signal = NSColor(hex: 0xE3263C)
    }

    // MARK: Type

    /// Bundled under the SIL Open Font License, so the look doesn't depend on what's installed.
    /// If they fail to load, `Font.custom` falls back to the system font and nothing breaks.
    static func registerFonts() {
        let urls = (Bundle.main.urls(forResourcesWithExtension: "ttf", subdirectory: nil) ?? [])
            + (Bundle.main.urls(forResourcesWithExtension: "ttf", subdirectory: "Fonts") ?? [])
        for url in urls {
            CTFontManagerRegisterFontsForURL(url as CFURL, .process, nil)
        }
    }

    /// JetBrains Mono: numbers, data and caps labels.
    static func mono(_ size: CGFloat, medium: Bool = false) -> Font {
        .custom(medium ? "JetBrainsMono-Medium" : "JetBrainsMono-Regular", fixedSize: size)
    }

    /// Instrument Serif: names and headlines.
    static func display(_ size: CGFloat) -> Font { .custom("InstrumentSerif-Regular", fixedSize: size) }

    /// Instrument Serif Italic: one-line status sentences.
    static func status(_ size: CGFloat) -> Font { .custom("InstrumentSerif-Italic", fixedSize: size) }

    static func monoNSFont(_ size: CGFloat, medium: Bool = false) -> NSFont {
        NSFont(name: medium ? "JetBrainsMono-Medium" : "JetBrainsMono-Regular", size: size)
            ?? .monospacedSystemFont(ofSize: size, weight: medium ? .medium : .regular)
    }
}

extension Color {
    init(hex: UInt32) {
        self.init(.sRGB, red: Double(hex >> 16 & 0xFF) / 255, green: Double(hex >> 8 & 0xFF) / 255,
                  blue: Double(hex & 0xFF) / 255)
    }
}

extension NSColor {
    convenience init(hex: UInt32) {
        self.init(srgbRed: CGFloat(hex >> 16 & 0xFF) / 255, green: CGFloat(hex >> 8 & 0xFF) / 255,
                  blue: CGFloat(hex & 0xFF) / 255, alpha: 1)
    }
}

// MARK: Labels

/// Mono caps at .2em tracking: section labels, values, buttons.
struct CapsLabel: View {
    let text: String
    var size: CGFloat = 10
    var color: Color = Nightgrid.paper3
    var medium = false

    init(_ text: String, size: CGFloat = 10, color: Color = Nightgrid.paper3, medium: Bool = false) {
        self.text = text
        self.size = size
        self.color = color
        self.medium = medium
    }

    var body: some View {
        Text(text.uppercased())
            .font(Nightgrid.mono(size, medium: medium))
            .tracking(size * 0.2)
            .foregroundStyle(color)
            .lineLimit(1)
    }
}

/// An indexed section: two-digit number, mono caps label, rule to the edge.
struct IndexedHeader: View {
    let index: Int
    let title: String

    var body: some View {
        HStack(spacing: 14) {
            CapsLabel(String(format: "%02d", index), color: Nightgrid.paper2)
            CapsLabel(title)
            Rectangle().fill(Nightgrid.rule).frame(height: 1)
        }
    }
}

// MARK: Frames

/// `+` marks centred on each corner of the rect they're drawn in.
struct Crosshairs: Shape {
    var arm: CGFloat = 4

    nonisolated func path(in rect: CGRect) -> Path {
        var path = Path()
        for corner in [CGPoint(x: rect.minX, y: rect.minY), CGPoint(x: rect.maxX, y: rect.minY),
                       CGPoint(x: rect.minX, y: rect.maxY), CGPoint(x: rect.maxX, y: rect.maxY)] {
            path.move(to: CGPoint(x: corner.x - arm, y: corner.y))
            path.addLine(to: CGPoint(x: corner.x + arm, y: corner.y))
            path.move(to: CGPoint(x: corner.x, y: corner.y - arm))
            path.addLine(to: CGPoint(x: corner.x, y: corner.y + arm))
        }
        return path
    }
}

/// A square ground with a 1 px frame. No glow, no shadow, radius 0.
struct HairlinePanel: View {
    var fill: Color = Nightgrid.ink0
    var opacity: Double = 0.96

    var body: some View {
        Rectangle().fill(fill.opacity(opacity))
            .overlay { Rectangle().strokeBorder(Nightgrid.rule, lineWidth: 1) }
    }
}

extension View {
    /// The Nightgrid stand-in for a glass surface.
    func hairlinePanel(opacity: Double = 0.96) -> some View {
        background { HairlinePanel(opacity: opacity) }
    }

    /// Crosshairs on the outer corners, `outset` points beyond the view's edge.
    func crosshairCorners(outset: CGFloat = 0, arm: CGFloat = 4, color: Color = Nightgrid.paper3) -> some View {
        overlay {
            Crosshairs(arm: arm)
                .stroke(color, lineWidth: 1)
                .padding(-outset)
                .allowsHitTesting(false)
        }
    }
}

// MARK: Controls

/// Mono caps in a hairline box; pressing inverts it.
struct NightgridButtonStyle: ButtonStyle {
    var prominent = false
    @Environment(\.isEnabled) private var isEnabled

    func makeBody(configuration: Configuration) -> some View {
        let inverted = configuration.isPressed
        configuration.label
            .font(Nightgrid.mono(10, medium: true))
            .tracking(2)
            .textCase(.uppercase)
            .foregroundStyle(inverted ? Nightgrid.ink0 : (isEnabled ? (prominent ? Nightgrid.paper : Nightgrid.paper2)
                                                                  : Nightgrid.paper3))
            .padding(.horizontal, 10)
            .frame(minHeight: 24)
            .background(inverted ? Nightgrid.paper : Color.clear)
            .overlay { Rectangle().strokeBorder(prominent ? Nightgrid.paper2 : Nightgrid.rule, lineWidth: 1) }
            .contentShape(Rectangle())
    }
}

/// Label on the left, an ON/OFF block on the right. On is inverted, not coloured.
struct NightgridToggleStyle: ToggleStyle {
    func makeBody(configuration: Configuration) -> some View {
        Button {
            configuration.isOn.toggle()
        } label: {
            HStack {
                configuration.label
                Spacer(minLength: 12)
                HStack(spacing: 0) {
                    Text("ON")
                        .frame(width: 30, height: 18)
                        .foregroundStyle(configuration.isOn ? Nightgrid.ink0 : Nightgrid.paper3)
                        .background(configuration.isOn ? Nightgrid.paper : Color.clear)
                    Text("OFF")
                        .frame(width: 30, height: 18)
                        .foregroundStyle(configuration.isOn ? Nightgrid.paper3 : Nightgrid.paper)
                        .background(configuration.isOn ? Color.clear : Nightgrid.ink2)
                }
                .font(Nightgrid.mono(9, medium: true))
                .tracking(1.8)
                .overlay { Rectangle().strokeBorder(Nightgrid.rule, lineWidth: 1) }
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityValue(configuration.isOn ? "On" : "Off")
    }
}

/// A pop-up of choices, drawn as a hairline box with the value in mono caps.
struct NightgridPicker<Value: Hashable & Identifiable>: View {
    @Binding var selection: Value
    let options: [Value]
    let title: (Value) -> String

    var body: some View {
        Menu {
            ForEach(options) { option in
                Button {
                    selection = option
                } label: {
                    if option == selection { Label(title(option), systemImage: "checkmark") } else { Text(title(option)) }
                }
            }
        } label: {
            HStack(spacing: 10) {
                CapsLabel(title(selection), color: Nightgrid.paper, medium: true)
                Image(systemName: "chevron.up.chevron.down")
                    .font(.system(size: 8, weight: .regular))
                    .foregroundStyle(Nightgrid.paper3)
            }
            .padding(.horizontal, 10)
            .frame(height: 24)
            .overlay { Rectangle().strokeBorder(Nightgrid.rule, lineWidth: 1) }
            .contentShape(Rectangle())
        }
        .menuStyle(.button)
        .menuIndicator(.hidden)
        .buttonStyle(.plain)
        .fixedSize()
    }
}

/// The live dot: a red square on a 0.5 Hz step blink. Steady when motion is reduced.
struct LiveDot: View {
    var size: CGFloat = 6
    var blinks = true
    @Environment(\.accessibilityReduceMotion) private var reduceMotion

    var body: some View {
        if blinks && !reduceMotion {
            TimelineView(.periodic(from: .now, by: 1)) { context in
                dot.opacity(Int(context.date.timeIntervalSinceReferenceDate) % 2 == 0 ? 1 : 0)
            }
        } else {
            dot
        }
    }

    private var dot: some View {
        Rectangle().fill(Nightgrid.signal).frame(width: size, height: size)
    }
}

/// A real Code 128 barcode of real data (here, the build), never decoration only.
struct Barcode: View {
    let message: String
    var height: CGFloat = 26

    var body: some View {
        if let image = Self.render(message) {
            Image(decorative: image, scale: 1)
                .renderingMode(.template)
                .interpolation(.none)
                .resizable()
                // One point per module keeps every bar on whole pixels.
                .frame(width: CGFloat(image.width), height: height)
                .accessibilityLabel(message)
        }
    }

    private static func render(_ message: String) -> CGImage? {
        let code = CIFilter.code128BarcodeGenerator()
        code.message = Data(message.utf8)
        code.quietSpace = 0
        // Black bars on white, turned into opaque bars on clear so they take the foreground colour.
        guard let bars = code.outputImage?.applyingFilter("CIColorInvert").applyingFilter("CIMaskToAlpha") else {
            return nil
        }
        return CIContext().createCGImage(bars, from: bars.extent)
    }
}

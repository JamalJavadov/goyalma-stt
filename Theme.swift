import SwiftUI

/// GöyAlma palette, shared with GöyAlma TTS. Text pairs are at least 7:1, control edges at least 3:1.
enum Theme {
    static func hex(_ value: UInt32, _ alpha: Double = 1) -> Color {
        Color(.sRGB, red: Double(value >> 16 & 0xFF) / 255, green: Double(value >> 8 & 0xFF) / 255,
              blue: Double(value & 0xFF) / 255, opacity: alpha)
    }
    static let base = hex(0x0A1120)
    static let panel = hex(0x0F1A30)
    static let raised = hex(0x1A2A4C)
    static let line = hex(0xDCEAFF, 0.12)
    static let edge = hex(0x7485A6)
    static let text = hex(0xF8FAFF)
    static let muted = hex(0xA9B5CC)
    static let primary = hex(0x1E5BFF)
    static let sky = hex(0x89BEFF)
    static let good = hex(0x4ADE9B)
    static let bad = hex(0xFF8A8A)
    static let record = hex(0xFF6B6B)
}

/// A physical key, drawn the way it looks on the keyboard.
struct Keycap: View {
    let title: String
    var large = false
    var body: some View {
        Text(title)
            .font(.system(size: large ? 15 : 11.5, weight: .semibold))
            .foregroundStyle(Theme.text)
            .fixedSize()
            .padding(.horizontal, large ? 15 : 8)
            .frame(height: large ? 38 : 22)
            .background(RoundedRectangle(cornerRadius: large ? 9 : 6, style: .continuous)
                .fill(LinearGradient(colors: [Theme.hex(0x2A3D68), Theme.raised], startPoint: .top, endPoint: .bottom))
                .shadow(color: .black.opacity(0.45), radius: 0, y: large ? 2.5 : 1.5))
            .overlay(RoundedRectangle(cornerRadius: large ? 9 : 6, style: .continuous).strokeBorder(Theme.hex(0xDCEAFF, 0.24)))
    }
}

struct Card<Content: View>: View {
    let title: String
    @ViewBuilder let content: Content
    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(title).font(.system(size: 12.5, weight: .semibold)).foregroundStyle(Theme.muted)
                .padding(.leading, 4).accessibilityAddTraits(.isHeader)
            VStack(spacing: 0) { content }
                .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Theme.panel))
                .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).strokeBorder(Theme.line))
        }
    }
}

struct Separator: View {
    var body: some View { Rectangle().fill(Theme.line).frame(height: 1).padding(.leading, 16) }
}

struct Row<Trailing: View>: View {
    let title: String
    let detail: String
    var alert = false
    @ViewBuilder let trailing: Trailing
    var body: some View {
        HStack(spacing: 14) {
            VStack(alignment: .leading, spacing: 3) {
                Text(title).font(.system(size: 13.5, weight: .medium)).foregroundStyle(Theme.text)
                (alert ? Text(Image(systemName: "exclamationmark.triangle.fill")) + Text(" " + detail) : Text(detail))
                    .font(.system(size: 12)).foregroundStyle(alert ? Theme.bad : Theme.muted)
                    .fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 8)
            trailing
        }
        .padding(.horizontal, 16).padding(.vertical, 9)
    }
}

struct BrandSwitch: ToggleStyle {
    @Environment(\.accessibilityReduceMotion) private var still
    func makeBody(configuration: Configuration) -> some View {
        Button { configuration.isOn.toggle() } label: {
            Capsule().fill(configuration.isOn ? Theme.primary : Theme.hex(0x24324F))
                .overlay(Capsule().strokeBorder(configuration.isOn ? Theme.sky.opacity(0.55) : Theme.edge))
                .overlay(alignment: configuration.isOn ? .trailing : .leading) {
                    Circle().fill(.white).padding(3.5)
                }
                .frame(width: 42, height: 25)
                .animation(still ? nil : .easeOut(duration: 0.16), value: configuration.isOn)
        }
        .buttonStyle(.plain)
        .accessibilityRepresentation { Toggle(isOn: configuration.$isOn) { configuration.label } }
    }
}

struct BrandButton: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(.system(size: 12.5, weight: .semibold)).foregroundStyle(.white)
            .padding(.horizontal, 14).frame(height: 30)
            .background(RoundedRectangle(cornerRadius: 8, style: .continuous)
                .fill(configuration.isPressed ? Theme.hex(0x1C4FD5) : Theme.primary))
    }
}

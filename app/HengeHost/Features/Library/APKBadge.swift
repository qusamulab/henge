import SwiftUI

/// Keep the same initials and color in the list and on the detail screen.
struct APKBadge: View {
    let name: String
    let package: String
    let size: CGFloat

    private var initials: String {
        let words = name.split { !$0.isLetter && !$0.isNumber }
        guard let first = words.first else { return "?" }
        if words.count == 1 { return String(first.prefix(2)).uppercased() }
        return words.prefix(2).compactMap(\.first).map { $0.uppercased() }.joined()
    }

    private var color: Color {
        // A stable hash avoids changing colors on each launch.
        let palette = [
            Color(red: 0.16, green: 0.32, blue: 0.44),
            Color(red: 0.64, green: 0.25, blue: 0.16),
            Color(red: 0.23, green: 0.41, blue: 0.34),
            Color(red: 0.35, green: 0.29, blue: 0.49),
            Color(red: 0.52, green: 0.35, blue: 0.14),
            Color(red: 0.12, green: 0.39, blue: 0.43)
        ]
        let hash = (package.isEmpty ? name : package).utf8.reduce(UInt32(2166136261)) { ($0 ^ UInt32($1)) &* 16777619 }
        return palette[Int(hash) % palette.count]
    }

    var body: some View {
        Text(initials)
            .font(.system(size: size * 0.38, weight: .semibold, design: .rounded))
            .lineLimit(1).minimumScaleFactor(0.6)
            .foregroundStyle(.white)
            .padding(4)
            .frame(width: size, height: size)
            .background(color.gradient, in: RoundedRectangle(cornerRadius: size * 0.25, style: .continuous))
            .accessibilityHidden(true)
    }
}

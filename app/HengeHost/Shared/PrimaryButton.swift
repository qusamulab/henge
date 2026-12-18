import SwiftUI

/// Keep the main action readable inside lists and at accessibility text sizes.
struct PrimaryButton: View {
    @Environment(\.colorScheme) private var scheme
    @Environment(\.dynamicTypeSize) private var typeSize
    let title: LocalizedStringKey
    let systemImage: String
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 8) {
                if !typeSize.isAccessibilitySize {
                    Image(systemName: systemImage).accessibilityHidden(true)
                }
                Text(title)
                    .multilineTextAlignment(.center)
                    .lineLimit(nil)
                    .fixedSize(horizontal: false, vertical: true)
            }
            .font(.headline)
            .frame(maxWidth: .infinity)
            .foregroundStyle(scheme == .dark ? Color.black : .white)
        }
        .buttonStyle(.borderedProminent)
        .controlSize(.large)
    }
}

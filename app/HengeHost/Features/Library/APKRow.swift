import SwiftUI

struct FavoriteButton: View {
    @EnvironmentObject private var library: APKLibrary
    let apk: APKFile

    var body: some View {
        let favorite = library.favorites.contains(apk.key)
        Button {
            library.toggleFavorite(apk)
        } label: {
            Label(favorite ? "Remove from Favorites" : "Add to Favorites",
                  systemImage: favorite ? "star.fill" : "star")
        }
    }
}

struct APKRow: View {
    let apk: APKFile
    let favorite: Bool
    @Environment(\.dynamicTypeSize) private var typeSize

    var body: some View {
        HStack(spacing: 12) {
            if !typeSize.isAccessibilitySize {
                APKBadge(name: apk.displayName, package: apk.info?.package ?? "", size: 48)
            }
            VStack(alignment: .leading, spacing: 3) {
                HStack(spacing: 6) {
                    Text(apk.displayName)
                        .font(.headline)
                        .lineLimit(typeSize.isAccessibilitySize ? nil : 1)
                    if favorite {
                        Image(systemName: "star.fill")
                            .font(.caption)
                            .foregroundStyle(.orange)
                            .accessibilityLabel("Favorite")
                    }
                }
                if let info = apk.info {
                    Text(info.package)
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                        .lineLimit(1)
                        .truncationMode(.middle)
                }
                ViewThatFits(in: .horizontal) {
                    HStack(spacing: 5) {
                        if apk.displayName != apk.name {
                            Text(apk.fileName)
                            Text("·")
                        }
                        Text(apk.size.formatted(.byteCount(style: .file)))
                        Text("·")
                        Text(apk.dateAdded.formatted(date: .abbreviated, time: .omitted))
                    }
                    VStack(alignment: .leading, spacing: 2) {
                        if apk.displayName != apk.name {
                            Text(apk.fileName).lineLimit(2).truncationMode(.middle)
                        }
                        Text("\(apk.size.formatted(.byteCount(style: .file))) · \(apk.dateAdded.formatted(date: .abbreviated, time: .omitted))")
                    }
                }
                .font(.caption)
                .foregroundStyle(.secondary)
            }
        }
        .padding(.vertical, 4)
    }
}

#Preview("Library rows") {
    let file = APKFile(url: URL(fileURLWithPath: "/example.apk"), size: 4200000,
                       dateAdded: Date(timeIntervalSince1970: 1770000000))
    List {
        APKRow(apk: file, favorite: true)
        APKRow(apk: file, favorite: false)
    }
}

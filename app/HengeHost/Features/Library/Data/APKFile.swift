import Foundation

struct APKFile: Identifiable, Hashable, Sendable {
    let url: URL
    let size: Int64
    let dateAdded: Date
    var modified: Date?
    var info: Info?
    var id: URL { url }

    struct Info: Hashable, Sendable {
        let label: String
        let package: String

        init(_ metadata: APKMetadata) {
            label = metadata.label
            package = metadata.package
        }
    }

    // Relative identity survives moves of the iOS container. A replacement file
    // with the same name must not inherit a deleted import's star.
    struct Key: Hashable, Codable, Sendable {
        let name: String
        let added: Date
    }

    var key: Key { Key(name: fileName, added: dateAdded) }
    var displayName: String {
        guard let label = info?.label, !label.isEmpty else { return name }
        return label
    }
    var name: String { url.deletingPathExtension().lastPathComponent }
    var fileName: String { url.lastPathComponent }
}

enum APKSortOrder: String, CaseIterable {
    case newest, name, largest

    var title: String {
        switch self {
        case .newest: return "Newest First"
        case .name: return "Name"
        case .largest: return "Largest First"
        }
    }

    func files(in files: [APKFile], matching query: String, favorites: Set<APKFile.Key>? = nil) -> [APKFile] {
        let query = query.trimmingCharacters(in: .whitespacesAndNewlines)
        return files.filter { file in
            guard favorites?.contains(file.key) != false else { return false }
            return query.isEmpty || file.fileName.localizedStandardContains(query)
                || file.info?.label.localizedStandardContains(query) == true
                || file.info?.package.localizedStandardContains(query) == true
        }.sorted { lhs, rhs in
            switch self {
            case .newest where lhs.dateAdded != rhs.dateAdded: return lhs.dateAdded > rhs.dateAdded
            case .largest where lhs.size != rhs.size: return lhs.size > rhs.size
            case .name where lhs.displayName != rhs.displayName:
                let order = lhs.displayName.localizedStandardCompare(rhs.displayName)
                if order != .orderedSame { return order == .orderedAscending }
                fallthrough
            default:
                let order = lhs.fileName.localizedStandardCompare(rhs.fileName)
                return order == .orderedSame ? lhs.url.path < rhs.url.path : order == .orderedAscending
            }
        }
    }
}

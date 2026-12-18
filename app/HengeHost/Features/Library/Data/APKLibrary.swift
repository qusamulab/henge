import Foundation
import Combine
import os

/// Main-actor state for the library; copying and validating APKs happens in a background task.
@MainActor
final class APKLibrary: ObservableObject {
    @Published private(set) var apks: [APKFile] = []
    @Published private(set) var favorites: Set<APKFile.Key> = []
    @Published private(set) var indexing = false
    struct ImportProgress {
        let fileName: String
        let position: Int
        let total: Int
    }

    @Published private(set) var progress: ImportProgress?
    var importing: Bool { progress != nil }
    @Published var lastError: String?

    private let log = Logger(subsystem: Bundle.main.bundleIdentifier ?? "henge", category: "library")
    private let storage: APKStorage
    var directory: URL { storage.directory }

    init(directory: URL = APKStorage.applicationDirectory) {
        storage = APKStorage(directory: directory)
        reload()
        do {
            favorites = try storage.favorites().intersection(apks.map(\.key))
        } catch {
            lastError = "Could not read favorites: \(error.localizedDescription)"
        }
    }

    private func reload(imported: [String: APKFile.Info] = [:]) {
        do {
            let previous = Dictionary(uniqueKeysWithValues: apks.map { ($0.key, $0) })
            apks = try storage.files().map { file in
                var file = file
                if let old = previous[file.key], old.size == file.size, old.modified == file.modified {
                    file.info = old.info
                } else {
                    file.info = imported[file.fileName]
                }
                return file
            }
        } catch {
            lastError = "Could not read the library: \(error.localizedDescription)"
        }
    }

    /// Only parse new or changed files. Unreadable APKs remain accessible by filename.
    func refresh() async {
        reload()
        guard !indexing else { return }
        indexing = true
        defer { indexing = false }
        let pending = apks.filter { $0.info == nil }
        guard !pending.isEmpty else { return }
        let indexed = await Task.detached(priority: .utility) {
            var results: [APKFile: APKFile.Info] = [:]
            for file in pending {
                if let metadata = try? APKMetadata.read(from: file.url) {
                    results[file] = APKFile.Info(metadata)
                }
            }
            return results
        }.value
        // A delete, import or refresh may have changed the list while we were reading.
        apks = apks.map { file in
            var file = file
            if let info = indexed[file] { file.info = info }
            return file
        }
    }

    func toggleFavorite(_ file: APKFile) {
        var updated = favorites
        if !updated.insert(file.key).inserted { updated.remove(file.key) }
        updateFavorites(updated)
    }

    private func updateFavorites(_ updated: Set<APKFile.Key>) {
        guard updated != favorites else { return }
        do {
            try storage.saveFavorites(updated)
            favorites = updated
        } catch {
            lastError = "Could not save favorites: \(error.localizedDescription)"
        }
    }

    /// Report every failed selection together, while keeping successfully imported APKs.
    @discardableResult
    func importFiles(from sources: [URL]) async -> Int {
        guard !importing else { return 0 }
        defer { progress = nil }
        let storage = storage
        var errors: [String] = []
        var summaries: [String: APKFile.Info] = [:]
        for (index, source) in sources.enumerated() {
            progress = ImportProgress(fileName: source.lastPathComponent, position: index + 1, total: sources.count)
            do {
                let imported = try await Task.detached(priority: .userInitiated) {
                    let item = try storage.importFile(from: source)
                    // Keep unsupported APKs inspectable. Conversion errors appear in their report.
                    _ = try? APKPreparation.prepare(item.url)
                    return item
                }.value
                summaries[imported.url.lastPathComponent] = imported.info
            } catch {
                errors.append("\(source.lastPathComponent): \(error.localizedDescription)")
            }
        }
        lastError = nil
        reload(imported: summaries)
        if !errors.isEmpty { lastError = "Could not import:\n" + errors.joined(separator: "\n") }
        log.log("import finished: \(summaries.count) of \(sources.count) files")
        return summaries.count
    }

    func delete(_ files: [APKFile]) {
        var errors: [String] = []
        var remaining = favorites
        for apk in files {
            do {
                try storage.delete(apk)
                remaining.remove(apk.key)
            } catch {
                errors.append("\(apk.fileName): \(error.localizedDescription)")
            }
        }
        lastError = nil
        reload()
        updateFavorites(remaining)
        if !errors.isEmpty { lastError = "Could not delete:\n" + errors.joined(separator: "\n") }
    }
}

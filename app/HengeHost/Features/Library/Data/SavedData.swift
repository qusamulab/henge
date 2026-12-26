import Foundation

/// What the guests have stored: one directory per package, kept when the APK is deleted or replaced.
struct SavedData: Sendable {
    var root = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        .appendingPathComponent("henge/data", isDirectory: true)

    /// `APKMetadata` has checked that a package is a plain directory name.
    func directory(for package: String) -> URL { root.appendingPathComponent(package, isDirectory: true) }

    /// The bytes of all files, or 0 if there is nothing.
    func size(of package: String) -> Int64 {
        let keys: Set<URLResourceKey> = [.isRegularFileKey, .fileSizeKey]
        guard let files = FileManager.default.enumerator(at: directory(for: package), includingPropertiesForKeys: Array(keys)) else { return 0 }
        return files.reduce(0) { total, item in
            guard let values = try? (item as? URL)?.resourceValues(forKeys: keys), values.isRegularFile == true else { return total }
            return total + Int64(values.fileSize ?? 0)
        }
    }

    func delete(_ package: String) throws {
        let directory = directory(for: package)
        guard FileManager.default.fileExists(atPath: directory.path) else { return }
        try FileManager.default.removeItem(at: directory)
    }
}

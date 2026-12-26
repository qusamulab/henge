import Foundation

/// The classes, methods and fields the APK's DEX files use that neither the APK nor henge-vm has.
struct JavaCompatibility: Sendable {
    /// Lines such as `method Landroid/media/SoundPool;->play(IFFIIF)I`, sorted.
    let missing: [String]
    let error: String?

    var summary: String {
        if error != nil { return "Java code could not be checked" }
        return missing.isEmpty ? "All Java references found" : "\(missing.count) missing Java reference\(missing.count == 1 ? "" : "s")"
    }

    /// Nil for an APK whose Java code henge does not run.
    static func check(_ apk: URL, metadata: APKMetadata) -> JavaCompatibility? {
        guard metadata.hasDex, !metadata.nativeActivity else { return nil }
        var error = [CChar](repeating: 0, count: 512)
        guard let handle = henge_apk_open(apk.path, &error, error.count) else {
            return JavaCompatibility(missing: [], error: String(cString: error))
        }
        defer { henge_apk_close(handle) }
        guard let text = henge_dex_check(handle, &error, error.count) else {
            return JavaCompatibility(missing: [], error: String(cString: error))
        }
        defer { free(text) }
        return JavaCompatibility(missing: String(cString: text).split(separator: "\n").map(String.init), error: nil)
    }
}

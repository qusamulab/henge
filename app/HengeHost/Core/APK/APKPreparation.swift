import CryptoKit
import Foundation

/// Content-addressed unsigned output is independent of the signing identity. Signed output has
/// its own certificate key and age limit, so changing an identity never re-converts an ELF.
struct APKPreparation {
    struct Prepared {
        let digest: String
        let directory: URL
        let libraries: [Library]

        var compatibility: NativeCompatibility { NativeCompatibility(libraries) }
    }

    struct PreparationError: LocalizedError {
        let message: String
        var errorDescription: String? { message }
    }

    static var cacheDirectory: URL {
        FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0]
            .appendingPathComponent("henge/artifacts-v4", isDirectory: true)
    }

    // Increment when conversion/patch-island layout or code-signing output changes.
    private static let converterVersion = "converter-4-island-2"
    private static let signingVersion = "cms-2"
    /// A short lifetime prevents indefinite reuse of signatures made with short-lived identities.
    private static let signatureLifetime: TimeInterval = 86_400
    private static let lock = NSLock()

    private static var platform: henge_platform {
        #if os(macOS)
        return HENGE_PLATFORM_MACOS
        #elseif targetEnvironment(simulator)
        return HENGE_PLATFORM_IOSSIM
        #else
        return HENGE_PLATFORM_IOS
        #endif
    }

    // MARK: Conversion

    /// Converts every ARM64 library of the APK, or returns the cached result. A library that fails
    /// to convert is reported in `Library.error`; it does not fail the others.
    static func prepare(_ apk: URL, cache: URL = cacheDirectory) throws -> Prepared {
        let key = "\(try digest(of: apk))-\(converterVersion)-\(platform.rawValue)"
        let directory = cache.appendingPathComponent(key, isDirectory: true)
        lock.lock()
        defer { lock.unlock() }
        if let libraries = cachedLibraries(in: directory) {
            return Prepared(digest: key, directory: directory, libraries: libraries)
        }
        let libraries = try replaceDirectory(directory, stagingPrefix: ".prepare", in: cache) { staging in
            let libraries = try convertLibraries(of: apk, into: staging)
            try JSONEncoder().encode(libraries)
                .write(to: staging.appendingPathComponent("libraries.json"), options: .atomic)
            return libraries
        }
        return Prepared(digest: key, directory: directory, libraries: libraries)
    }

    /// On-demand native code uses the same file-backed converter and certificate-keyed signer.
    static func prepareLibrary(_ input: URL, signer: UnsafePointer<henge_signer>?,
                               cache: URL = cacheDirectory) throws -> URL {
        let key = "elf-\(try digest(of: input))-\(converterVersion)-\(platform.rawValue)"
        let directory = cache.appendingPathComponent(key, isDirectory: true)
        let library = Library(name: "library.so")
        try convertIfNeeded(input, to: directory.appendingPathComponent(library.dylibName),
                            record: directory.appendingPathComponent("digest"))
        let prepared = Prepared(digest: key, directory: directory, libraries: [library])
        return try sign(prepared, signer: signer, cache: cache).appendingPathComponent(library.dylibName)
    }

    /// The report of an earlier conversion, if all its files are still intact.
    private static func cachedLibraries(in directory: URL) -> [Library]? {
        guard let data = try? Data(contentsOf: directory.appendingPathComponent("libraries.json")),
              let libraries = try? JSONDecoder().decode([Library].self, from: data),
              libraries.allSatisfy({ $0.error != nil || isIntact($0, in: directory, digest: $0.digest) })
        else { return nil }
        return libraries
    }

    private static func convertLibraries(of apk: URL, into staging: URL) throws -> [Library] {
        var err = [CChar](repeating: 0, count: 512)
        guard let handle = henge_apk_open(apk.path, &err, err.count) else {
            throw PreparationError(message: String(cString: err))
        }
        defer { henge_apk_close(handle) }
        var indices: UnsafeMutablePointer<Int>?
        var count = 0
        guard henge_apk_native_libs(handle, "arm64-v8a", &indices, &count) == 0 else {
            throw PreparationError(message: "Could not list ARM64 libraries.")
        }
        defer { free(indices) }

        var libraries: [Library] = [], names = Set<String>()
        for index in UnsafeBufferPointer(start: indices, count: count) {
            guard let entry = henge_apk_name(handle, index) else { continue }
            let name = (String(cString: entry) as NSString).lastPathComponent
            guard names.insert(name).inserted else {
                throw PreparationError(message: "The APK contains duplicate library entries: \(name)")
            }
            libraries.append(try convertEntry(index, named: name, of: handle, into: staging))
        }
        return libraries
    }

    private static func convertEntry(_ index: Int, named name: String, of handle: OpaquePointer,
                                     into staging: URL) throws -> Library {
        var library = Library(name: name)
        let elf = staging.appendingPathComponent("input.so")
        defer { try? FileManager.default.removeItem(at: elf) }
        var err = [CChar](repeating: 0, count: 512)
        guard henge_apk_extract_file(handle, index, elf.path, &err, err.count) == 0 else {
            library.error = String(cString: err)
            return library
        }
        let output = staging.appendingPathComponent(library.dylibName)
        do {
            try convert(elf, to: output) { library.record($0) }
        } catch let error as PreparationError {
            library.error = error.message
            return library
        }
        library.digest = try digest(of: output)
        return library
    }

    private static func convertIfNeeded(_ input: URL, to output: URL, record: URL) throws {
        lock.lock()
        defer { lock.unlock() }
        try FileManager.default.createDirectory(at: output.deletingLastPathComponent(), withIntermediateDirectories: true)
        if let expected = try? String(contentsOf: record, encoding: .utf8), (try? digest(of: output)) == expected {
            return
        }
        try convert(input, to: output)
        try digest(of: output).write(to: record, atomically: true, encoding: .utf8)
    }

    /// Converts one ELF file to an unsigned dylib. `report` sees the result before it is freed.
    private static func convert(_ elf: URL, to output: URL, report: (henge_convert_result) -> Void = { _ in }) throws {
        var result = henge_convert_result()
        defer { henge_convert_result_free(&result) }
        var err = [CChar](repeating: 0, count: 512)
        let status = "@rpath/\(output.lastPathComponent)".withCString { installName in
            var opts = henge_convert_opts(platform: platform, install_name: installName, link_libsystem: 0)
            return henge_convert_file(elf.path, output.path, &opts, &result, &err, err.count)
        }
        guard status == 0 else { throw PreparationError(message: String(cString: err)) }
        report(result)
    }

    // MARK: Signing

    /// Signs the converted libraries (ad hoc without a signer), or returns the cached signed copies.
    static func sign(_ prepared: Prepared, signer: UnsafePointer<henge_signer>?,
                     cache: URL = cacheDirectory) throws -> URL {
        let identity = signer.map {
            hex(SHA256.hash(data: Data(bytes: $0.pointee.cert, count: $0.pointee.cert_len)))
        } ?? "adhoc"
        let signed = cache.appendingPathComponent("\(prepared.digest)-\(signingVersion)-\(identity)", isDirectory: true)
        lock.lock()
        defer { lock.unlock() }
        if isSigned(prepared, in: signed) { return signed }
        try replaceDirectory(signed, stagingPrefix: ".sign", in: cache) { staging in
            var hashes: [String: String] = [:]
            for library in prepared.libraries where library.error == nil {
                let output = staging.appendingPathComponent(library.dylibName)
                try sign(library, from: prepared.directory, to: output, signer: signer)
                hashes[library.dylibName] = try digest(of: output)
            }
            try JSONEncoder().encode(hashes).write(to: staging.appendingPathComponent("signed-files.json"))
            try Data().write(to: staging.appendingPathComponent("signed-at"))
        }
        return signed
    }

    private static func sign(_ library: Library, from directory: URL, to output: URL,
                             signer: UnsafePointer<henge_signer>?) throws {
        let input = directory.appendingPathComponent(library.dylibName)
        let identifier = String(library.name.dropLast(".so".count))
        var err = [CChar](repeating: 0, count: 512)
        guard henge_sign_file(input.path, output.path, identifier, signer, &err, err.count) == 0 else {
            throw PreparationError(message: "Sign \(library.name): \(String(cString: err))")
        }
    }

    /// Whether `directory` holds an intact and recent signature of every converted library.
    private static func isSigned(_ prepared: Prepared, in directory: URL) -> Bool {
        let stamp = directory.appendingPathComponent("signed-at")
        guard let attributes = try? FileManager.default.attributesOfItem(atPath: stamp.path),
              let date = attributes[.modificationDate] as? Date,
              (0..<signatureLifetime).contains(Date().timeIntervalSince(date)),
              let record = try? Data(contentsOf: directory.appendingPathComponent("signed-files.json")),
              let hashes = try? JSONDecoder().decode([String: String].self, from: record)
        else { return false }
        return prepared.libraries.allSatisfy {
            $0.error != nil || isIntact($0, in: directory, digest: hashes[$0.dylibName])
        }
    }

    // MARK: Files

    static func digest(of url: URL) throws -> String {
        let file = try FileHandle(forReadingFrom: url)
        defer { try? file.close() }
        var hash = SHA256()
        while let data = try file.read(upToCount: 1 << 20), !data.isEmpty { hash.update(data: data) }
        return hex(hash.finalize())
    }

    private static func hex(_ digest: SHA256.Digest) -> String {
        digest.map { String(format: "%02x", $0) }.joined()
    }

    private static func isIntact(_ library: Library, in directory: URL, digest expected: String?) -> Bool {
        guard let expected else { return false }
        return (try? digest(of: directory.appendingPathComponent(library.dylibName))) == expected
    }

    /// Fills a staging directory and moves it into place, so `directory` is never half-written.
    @discardableResult
    private static func replaceDirectory<T>(_ directory: URL, stagingPrefix: String, in cache: URL,
                                            fill: (URL) throws -> T) throws -> T {
        let fm = FileManager.default
        let staging = cache.appendingPathComponent("\(stagingPrefix)-\(UUID().uuidString)", isDirectory: true)
        try fm.createDirectory(at: staging, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: staging) }
        let value = try fill(staging)
        if fm.fileExists(atPath: directory.path) { try fm.removeItem(at: directory) }
        try fm.moveItem(at: staging, to: directory)
        return value
    }
}

private extension APKPreparation.Library {
    /// Copies the converter's report, whose C strings are freed after the conversion.
    mutating func record(_ result: henge_convert_result) {
        imports = (0..<result.nimports).map {
            APKPreparation.Symbol(name: String(cString: result.imports[$0].name), weak: result.imports[$0].weak != 0,
                                  type: UInt32(result.imports[$0].type))
        }
        exports = (0..<result.nexports).map { String(cString: result.exports[$0].name) }
        if let manifest = result.manifest_json,
           let object = try? JSONSerialization.jsonObject(with: Data(String(cString: manifest).utf8)) as? [String: Any] {
            soname = object["soname"] as? String
            needed = object["needed"] as? [String] ?? []
        }
    }
}

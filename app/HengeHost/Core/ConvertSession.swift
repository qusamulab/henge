import Foundation
import os

/// Inspects and prepares one APK, then selects its Java, NativeActivity, or sample entry point.
struct ConvertSession {
    enum Outcome {
        case finished
        case needsSurface(GuestLaunch)
        case active(RunningGuest)
    }

    private static let log = Logger(subsystem: Bundle.main.bundleIdentifier ?? "henge", category: "convert-run")
    let apk: URL
    let display: Bool
    let sink: (String, Bool) -> Void

    func run() -> Outcome {
        defer { fflush(stdout) }
        let runtime = GuestRuntime(signer: SigningStore.loadSigner(), log: { emit($0) })
        if let signer = runtime.signer {
            pass("signing identity: \(signer.summary)")
        } else {
            emit("note  no signing identity imported (Signing tab): libraries get an ad hoc signature, which iOS rejects")
        }

        guard let metadata = readMetadata() else { return .finished }
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        let dataDirectory = base.appendingPathComponent("henge/data/\(metadata.package)", isDirectory: true)
        guard let libraries = prepareLibraries(for: metadata, base: base, dataDirectory: dataDirectory,
                                               signer: runtime.signer) else { return .finished }

        // Claim the process immediately before installing callbacks and loading any guest code.
        var error = [CChar](repeating: 0, count: 512)
        guard henge_guest_begin(&error, error.count) == 0 else {
            fail(String(cString: error))
            return .finished
        }
        runtime.install(libraryDirectory: libraries.directory)

        if !metadata.nativeActivity && metadata.hasDex {
            return start(.java(apkPath: apk.path))
        }
        guard let target = metadata.nativeActivity ? metadata.entryLibrary : libraries.firstName else {
            fail("No entry point was found.")
            return .finished
        }
        return loadNativeLibrary(target, dataDirectory: dataDirectory)
    }

    private func readMetadata() -> APKMetadata? {
        var error = [CChar](repeating: 0, count: 512)
        guard let handle = henge_apk_open(apk.path, &error, error.count) else {
            fail("henge_apk_open(\(apk.lastPathComponent)): \(String(cString: error))")
            return nil
        }
        defer { henge_apk_close(handle) }
        pass("henge_apk_open(\(apk.lastPathComponent))")
        do {
            let metadata = try APKMetadata(reading: handle)
            pass("manifest: \(metadata.package)")
            if let issue = metadata.executionIssue {
                fail(issue)
                return nil
            }
            return metadata
        } catch {
            fail("read APK information: \(error.localizedDescription)")
            return nil
        }
    }

    private func prepareLibraries(for metadata: APKMetadata, base: URL, dataDirectory: URL,
                                  signer: SigningStore.Signer?) -> (directory: URL, firstName: String?)? {
        do {
            let prepared = try APKPreparation.prepare(apk)
            for library in prepared.libraries {
                for symbol in prepared.unresolved(in: library) {
                    let effect: String
                    if symbol.weak { effect = "weak" }
                    else if symbol.type == 2 { effect = "aborts if called" }
                    else { effect = "blocks loading" }
                    emit("note  \(library.name): unresolved \(symbol.name) (\(effect))")
                }
            }
            let issues = prepared.issues
            guard issues.isEmpty else {
                for issue in issues { fail(issue) }
                return nil
            }

            let directory: URL
            if UserDefaults.standard.bool(forKey: "usePrebuilt") {
                directory = base.appendingPathComponent("henge/run/\(metadata.package)", isDirectory: true)
            } else {
                directory = try APKPreparation.sign(prepared, signer: signer.map { UnsafePointer($0.pointer) })
            }
            try FileManager.default.createDirectory(at: dataDirectory, withIntermediateDirectories: true)
            pass("prepared \(prepared.libraries.count) libraries (conversion/signing cache)")
            return (directory, prepared.libraries.first?.name)
        } catch {
            fail(error.localizedDescription)
            return nil
        }
    }

    private func loadNativeLibrary(_ name: String, dataDirectory: URL) -> Outcome {
        var error = [CChar](repeating: 0, count: 512)
        guard let image = henge_load(name, &error, error.count) else {
            let message = String(cString: error)
            fail("henge_load(\(name)): \(message)")
            if message.contains("code signature invalid") {
                emit("      iOS rejected the signature. Libraries in the app container must be signed by your developer")
                emit("      team: import your .p12 in the Signing tab, then run again.")
            }
            return .finished
        }
        pass("henge_load(\(name))")

        if henge_dlsym(image, "ANativeActivity_onCreate") != nil {
            return start(.native(image: image, dataPath: dataDirectory.path, apkPath: apk.path))
        }
        if let add = henge_dlsym(image, "add") {
            typealias Add = @convention(c) (Int32, Int32) -> Int32
            let result = unsafeBitCast(add, to: Add.self)(2, 3)
            if result == 5 {
                pass("add(2, 3)                    = \(result)")
            } else {
                fail("add(2, 3) = \(result) (expected 5)")
            }
        } else {
            pass("no `add` export; skipped the sample call")
        }
        return .finished
    }

    private func start(_ launch: GuestLaunch) -> Outcome {
        if display { return .needsSurface(launch) }
        do {
            let guest = try launch.start()
            pass(guest.startMessage())
            return .active(guest)
        } catch {
            fail(error.localizedDescription)
            return .finished
        }
    }

    private func pass(_ line: String) { emit("PASS  \(line)") }
    private func fail(_ line: String) { emit("FAIL  \(line)", failed: true) }

    private func emit(_ line: String, failed: Bool = false) {
        print(line)
        Self.log.log("\(line, privacy: .public)")
        sink(line, failed)
    }
}

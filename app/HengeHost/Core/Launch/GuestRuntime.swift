import Foundation

/// Configures process-wide runtime services. Guest threads can log and call dlopen after Stop.
final class GuestRuntime {
    let signer: SigningStore.Signer?
    private let log: (String) -> Void

    init(signer: SigningStore.Signer?, log: @escaping (String) -> Void) {
        self.signer = signer
        self.log = log
    }

    deinit { signer?.free() }

    /// Returns the previous run's report before arming the recorder for this process.
    static func installCrashRecorder() -> String? {
        let files = FileManager.default
        let directory = files.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
            .appendingPathComponent("henge", isDirectory: true)
        do {
            try files.createDirectory(at: directory, withIntermediateDirectories: true)
        } catch {
            print("crash recorder: \(error.localizedDescription)")
            return nil
        }

        let path = directory.appendingPathComponent("last-crash.bin").path
        var report = [CChar](repeating: 0, count: 16384)
        let hasReport = henge_crash_read(path, &report, report.count) == 1
        var error = [CChar](repeating: 0, count: 512)
        if henge_crash_install(path, &error, error.count) != 0 {
            print("crash recorder: \(String(cString: error))")
        }
        return hasReport ? String(cString: report) : nil
    }

    func install(libraryDirectory: URL) {
        // Both callbacks share one process-lifetime retain after henge_guest_begin succeeds.
        let context = Unmanaged.passRetained(self).toOpaque()
        henge_set_elf_prepare({ input, output, capacity, context, errorBuffer, errorLength in
            guard let input, let output, let context else { return -1 }
            let runtime = Unmanaged<GuestRuntime>.fromOpaque(context).takeUnretainedValue()
            do {
                let source = URL(fileURLWithPath: String(cString: input))
                let signed = try APKPreparation.prepareLibrary(source, signer: runtime.signer.map { UnsafePointer($0.pointer) })
                guard signed.path.utf8.count < capacity else {
                    throw APKPreparation.PreparationError(message: "Converted path is too long.")
                }
                strlcpy(output, signed.path, capacity)
                return 0
            } catch {
                if let errorBuffer, errorLength > 0 {
                    strlcpy(errorBuffer, error.localizedDescription, errorLength)
                }
                return -1
            }
        }, context)

        henge_set_log_sink({ _, tag, message, context in
            guard let tag, let message, let context else { return }
            let runtime = Unmanaged<GuestRuntime>.fromOpaque(context).takeUnretainedValue()
            runtime.log("[\(String(cString: tag))] \(String(cString: message))")
        }, context)
        henge_set_library_path(libraryDirectory.path)
    }
}

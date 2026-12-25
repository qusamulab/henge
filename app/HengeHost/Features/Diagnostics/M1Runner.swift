import Foundation

/// One line of the M1 self-test, mirroring a PASS/FAIL line of tests/test_m1.c.
struct M1Check: Identifiable, Sendable {
    enum Group: String, CaseIterable, Sendable {
        case load = "Load"
        case symbols = "Symbols"
        case calls = "Calls"
    }

    let id = UUID()
    let group: Group
    let pass: Bool
    /// Short label, e.g. `add(2, 3)` or `henge_dlsym("add")`.
    let title: String
    /// Observed value / pointer / error message.
    let detail: String
    /// Expected value, set only for failed value checks.
    let expected: String?
    /// The exact line written to stdout and os Logger.
    let logLine: String
}

/// Result of one full run.
struct M1Report: Sendable {
    var checks: [M1Check] = []
    var dylibPath: String?
    var failures: Int { checks.filter { !$0.pass }.count }
    /// Exactly `PASS: m1 (0 failures)` / `FAIL: m1 (N failures)`; scripts grep for it.
    var summaryLine: String {
        let n = failures
        return "\(n == 0 ? "PASS" : "FAIL"): m1 (\(n) failure\(n == 1 ? "" : "s"))"
    }
}

/// Mirrors tests/test_m1.c: dlopen the bundled converted libadd.dylib, link it with
/// the henge mini linker, and call into the original Android code.
/// The test itself runs off the main thread; results are published on the main actor.
@MainActor
final class M1Runner: ObservableObject {
    enum State { case idle, running, finished }

    @Published private(set) var state: State = .idle
    @Published private(set) var report = M1Report()
    @Published private(set) var requiresRestart = false

    func refreshProcessState() {
        requiresRestart = henge_guest_started() != 0
    }

    var logText: String {
        (report.checks.map(\.logLine) + (state == .finished ? [report.summaryLine] : []))
            .joined(separator: "\n")
    }

    func run() {
        guard state == .idle else { return }
        defer { refreshProcessState() }
        state = .running
        report = M1Report()
        var error = [CChar](repeating: 0, count: 512)
        guard henge_guest_begin(&error, error.count) == 0 else {
            let message = String(cString: error)
            report.checks = [M1Check(group: .load, pass: false, title: "Fresh process", detail: message,
                                    expected: nil, logLine: "FAIL  \(message)")]
            state = .finished
            return
        }
        Task.detached(priority: .userInitiated) {
            let result = M1Session().run()
            await MainActor.run {
                self.report = result
                self.state = .finished
            }
        }
    }
}

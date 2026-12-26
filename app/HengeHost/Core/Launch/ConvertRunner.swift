import Combine
import Foundation

/// Coordinates a single APK run with the game screen. Guest startup and teardown run off the main actor.
@MainActor
final class ConvertRunner: ObservableObject {
    enum State: Equatable {
        case idle, running
        case awaitingSurface(GuestLaunch)
        case active(RunningGuest)
        case finished

        var isBusy: Bool {
            switch self {
            case .running, .awaitingSurface, .active: return true
            case .idle, .finished: return false
            }
        }

        var canStop: Bool {
            switch self {
            case .awaitingSurface, .active: return true
            case .idle, .running, .finished: return false
            }
        }
    }

    @Published private(set) var state: State = .idle
    @Published private(set) var lines: [String] = []
    @Published private(set) var failures = 0
    @Published private(set) var apkURL: URL?
    @Published private(set) var requiresRestart = false
    @Published private(set) var previousCrash: String?

    /// True while a game screen is up (the run was started with `display`).
    @Published private(set) var presenting = false
    private var autoStop: Task<Void, Never>?
    private var finishWatch: Task<Void, Never>?

    func refreshProcessState() { requiresRestart = henge_guest_started() != 0 }

    init() {
        previousCrash = GuestRuntime.installCrashRecorder()
    }

    /// Exactly `PASS: convert-run (0 failures)` / `FAIL: convert-run (N failures)`; scripts grep for it.
    var summaryLine: String {
        "\(failures == 0 ? "PASS" : "FAIL"): convert-run (\(failures) failure\(failures == 1 ? "" : "s"))"
    }

    var logText: String { (lines + (state == .finished ? [summaryLine] : [])).joined(separator: "\n") }

    /// Scripted headless runs can supply a delay before stopping the Activity.
    func run(apk: URL, stopAfter: TimeInterval? = nil, display: Bool = false) {
        guard !state.isBusy else { return }
        guard henge_guest_started() == 0 else {
            requiresRestart = true
            return
        }
        state = .running
        apkURL = apk.resolvingSymlinksInPath().standardizedFileURL
        lines = []
        failures = 0

        let session = ConvertSession(apk: apk, display: display) { [weak self] line, failed in
            DispatchQueue.main.async { self?.append(line, failed: failed) }
        }
        Task.detached(priority: .userInitiated) {
            let outcome = session.run()
            await self.didPrepare(outcome, stopAfter: stopAfter)
        }
    }

    private func didPrepare(_ outcome: ConvertSession.Outcome, stopAfter: TimeInterval?) {
        refreshProcessState()
        switch outcome {
        case .finished:
            finish()
        case .needsSurface(let launch):
            state = .awaitingSurface(launch)
            presenting = true
        case .active(let guest):
            activate(guest)
            if let stopAfter {
                autoStop = Task { [weak self] in
                    try? await Task.sleep(nanoseconds: UInt64(stopAfter * 1e9))
                    guard !Task.isCancelled else { return }
                    self?.stop()
                }
            }
        }
    }

    func startActivity(display: GameDisplay, width: Int, height: Int) {
        guard case .awaitingSurface(let launch) = state else { return }
        state = .running
        let surface = GuestSurface(display: display, width: Int32(width), height: Int32(height))
        Task {
            do {
                let guest = try await Task.detached(priority: .userInitiated) {
                    try launch.start(on: surface)
                }.value
                append("PASS  \(guest.startMessage(on: surface))", failed: false)
                activate(guest)
            } catch {
                append("FAIL  \(error.localizedDescription)", failed: true)
                presenting = false
                finish()
            }
        }
    }

    /// Closes the game screen when the guest finishes by itself.
    private func activate(_ guest: RunningGuest) {
        state = .active(guest)
        finishWatch = Task { [weak self] in
            while !guest.hasFinished {
                do { try await Task.sleep(for: .milliseconds(200)) } catch { return }
            }
            guard !Task.isCancelled, let self else { return }
            append("note  the app finished", failed: false)
            stop()
        }
    }

    func resize(width: Int, height: Int) {
        guard case .active(let guest) = state else { return }
        guest.resize(width: Int32(width), height: Int32(height))
    }

    func touch(_ phase: henge_touch_phase, id: Int32, x: Float, y: Float) {
        guard case .active(let guest) = state else { return }
        guest.touch(phase, id: id, x: x, y: y)
    }

    func key(_ code: Int32, down: Bool) {
        guard case .active(let guest) = state else { return }
        guest.key(code, down: down)
    }

    func gamepad(_ pad: Int32, _ change: GamepadState.Change) {
        guard case .active(let guest) = state else { return }
        switch change {
        case let .button(code, down): guest.padButton(pad, code: code, down: down)
        case let .axes(values): guest.padAxes(pad, values)
        }
    }

    func pressBack() {
        key(HENGE_KEY_BACK, down: true)
        key(HENGE_KEY_BACK, down: false)
    }

    func stop() {
        switch state {
        case .awaitingSurface:
            presenting = false
            append("note  closed before the surface was ready", failed: false)
            finish()
        case .active(let guest):
            state = .running
            presenting = false
            autoStop?.cancel()
            autoStop = nil
            finishWatch?.cancel()
            finishWatch = nil
            Task {
                await Task.detached(priority: .userInitiated) { guest.stop() }.value
                append("PASS  guest stopped (onDestroy returned)", failed: false)
                finish()
            }
        case .idle, .running, .finished:
            break
        }
    }

    private func finish() {
        state = .finished
        print(summaryLine)
        fflush(stdout)
    }

    private func append(_ line: String, failed: Bool) {
        switch state {
        case .running, .active: print(line)
        case .idle, .awaitingSurface, .finished: break
        }
        lines.append(line)
        if failed { failures += 1 }
    }
}

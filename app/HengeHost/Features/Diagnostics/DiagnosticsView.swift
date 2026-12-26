import SwiftUI
import UIKit

struct DiagnosticsView: View {
    @EnvironmentObject private var runner: M1Runner
    @EnvironmentObject private var gamepads: GamepadInput
    @State private var debuggerAttached = DeviceInfo.debuggerAttached
    @State private var copied = false

    var body: some View {
        NavigationStack {
            ScrollViewReader { proxy in
                List {
                    Section {
                        StatusHeader(state: runner.state, report: runner.report, requiresRestart: runner.requiresRestart)
                        if runner.state == .idle && !runner.requiresRestart {
                            PrimaryButton(title: "Run Self-Test", systemImage: "play.fill", action: runner.run)
                        }
                    } footer: {
                        if runner.state != .running {
                            Text(runner.requiresRestart
                                 ? "Close henge from the app switcher and reopen it before running an APK or another test."
                                 : "After this test, you’ll need to restart henge to run an APK.")
                        }
                    }
                    ForEach(M1Check.Group.allCases, id: \.self) { group in
                        let checks = runner.report.checks.filter { $0.group == group }
                        if !checks.isEmpty {
                            Section(group.rawValue) {
                                ForEach(checks) { CheckRow(check: $0) }
                            }
                        }
                    }

                    controllers
                    environment.id("environment")
                }
                .onChange(of: runner.state) { state in
                    if state == .finished, let target = UserDefaults.standard.string(forKey: "diagnosticsScroll") {
                        proxy.scrollTo(target, anchor: .top)
                    }
                }
            }
            .navigationTitle("Diagnostics")
            .onAppear {
                runner.refreshProcessState()
                debuggerAttached = DeviceInfo.debuggerAttached
            }
            .toolbar {
                if runner.state == .finished {
                    ToolbarItemGroup(placement: .navigationBarTrailing) {
                        Button {
                            UIPasteboard.general.string = runner.logText
                            copied = true
                        } label: {
                            Label(copied ? "Log Copied" : "Copy Log", systemImage: copied ? "checkmark" : "doc.on.doc")
                        }
                        .task(id: copied) {
                            guard copied else { return }
                            try? await Task.sleep(for: .seconds(2))
                            copied = false
                        }
                        ShareLink(item: runner.logText) {
                            Label("Share Log", systemImage: "square.and.arrow.up")
                        }
                    }
                }
            }
        }
    }

    private var controllers: some View {
        Section {
            if gamepads.pads.isEmpty { Text("None connected").foregroundStyle(.secondary) }
            ForEach(gamepads.pads) { ControllerRow(pad: $0) }
        } header: {
            Text("Game Controllers")
        } footer: {
            Text("Press a button to check what henge receives.")
        }
    }

    private var environment: some View {
        Section {
            LabeledContent("OS", value: DeviceInfo.osVersion)
            LabeledContent("Runtime", value: DeviceInfo.runtimeKind)
            LabeledContent("CPU", value: DeviceInfo.cpuArch)
            LabeledContent("Debugger") {
                HStack(spacing: 6) {
                    Image(systemName: debuggerAttached ? "ladybug.fill" : "ladybug")
                        .accessibilityHidden(true)
                    Text(debuggerAttached ? "Attached" : "Detached")
                }
                .foregroundStyle(debuggerAttached ? .orange : .secondary)
            }
            if let path = runner.report.dylibPath {
                LabeledContent("Dylib platform",
                               value: DeviceInfo.machOPlatform(atPath: path) ?? "unknown")
                VStack(alignment: .leading, spacing: 4) {
                    Text("Dylib path")
                    Text(path)
                        .font(.caption.monospaced())
                        .foregroundStyle(.secondary)
                        .textSelection(.enabled)
                }
            }
        } header: {
            Text("Environment")
        } footer: {
            Text("For a standalone result, run the test with the debugger detached.")
        }
    }
}

private struct ControllerRow: View {
    @ObservedObject var pad: GamepadInput.Pad

    var body: some View {
        Label {
            VStack(alignment: .leading, spacing: 3) {
                Text(pad.name)
                Text(pad.state.description).font(.footnote.monospaced()).foregroundStyle(.secondary)
            }
        } icon: {
            Image(systemName: "gamecontroller.fill")
        }
        .accessibilityElement(children: .combine)
    }
}

private struct StatusHeader: View {
    let state: M1Runner.State
    let report: M1Report
    let requiresRestart: Bool

    var body: some View {
        HStack(spacing: 16) {
            icon
                .font(.largeTitle)
                .frame(width: 48)
                .accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 4) {
                Text(title).font(.title3.bold())
                Text(subtitle).font(.subheadline).foregroundStyle(.secondary)
            }
        }
        .padding(.vertical, 8)
        .accessibilityElement(children: .combine)
    }

    @ViewBuilder private var icon: some View {
        switch state {
        case .idle:
            Image(systemName: requiresRestart ? "arrow.clockwise.circle" : "stethoscope")
                .foregroundStyle(.tint)
        case .running:
            ProgressView().controlSize(.large)
        case .finished:
            Image(systemName: report.failures == 0 ? "checkmark.seal.fill" : "xmark.seal.fill")
                .foregroundStyle(report.failures == 0 ? .green : .red)
        }
    }

    private var title: String {
        switch state {
        case .idle: return requiresRestart ? "Restart Required" : "Runtime self-test"
        case .running: return "Running self-test…"
        case .finished: return "\(report.checks.count - report.failures) of \(report.checks.count) checks passed"
        }
    }

    private var subtitle: String {
        switch state {
        case .idle: return requiresRestart ? "This session has already loaded native code."
            : "Check library loading, symbol lookup and native calls with the bundled sample."
        case .running: return "Checking the converted libadd library."
        case .finished: return report.failures == 0 ? "The bundled sample passed all checks." : "See the failed checks below."
        }
    }
}

private struct CheckRow: View {
    let check: M1Check

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 12) {
            Image(systemName: check.pass ? "checkmark.circle.fill" : "xmark.circle.fill")
                .foregroundStyle(check.pass ? .green : .red)
                .accessibilityLabel(check.pass ? "Passed" : "Failed")
            VStack(alignment: .leading, spacing: 3) {
                Text(check.title)
                    .font(.callout.monospaced().weight(.medium))
                Text(check.detail)
                    .font(.footnote.monospaced())
                    .foregroundStyle(.secondary)
                    .lineLimit(3)
                    .truncationMode(.middle)
                if let expected = check.expected {
                    Text("expected \(expected)")
                        .font(.footnote.monospaced())
                        .foregroundStyle(.red)
                }
            }
        }
        .accessibilityElement(children: .combine)
    }
}

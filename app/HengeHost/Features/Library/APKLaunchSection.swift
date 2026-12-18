import SwiftUI

struct APKLaunchSection: View {
    @EnvironmentObject private var converter: ConvertRunner
    let apk: APKFile
    let metadata: APKMetadata?
    let report: APKCompatibilityReport?
    let isCurrentRun: Bool

    private var name: String {
        guard let label = metadata?.label, !label.isEmpty else { return apk.displayName }
        return label
    }

    private var explanation: String? {
        if converter.state.isBusy {
            return isCurrentRun ? nil : "Stop the current APK before starting another one."
        }
        if converter.requiresRestart {
            return "Close henge from the app switcher and reopen it before the next run."
        }
        if let issue = metadata?.executionIssue { return issue }
        if let report, !report.canAttemptLaunch {
            return "Review the compatibility issues below before running this APK."
        }
        if report != nil { return "Only run APKs you trust. Restart henge before your next run." }
        return nil
    }

    var body: some View {
        Section {
            VStack(alignment: .leading, spacing: 16) {
                HStack(spacing: 16) {
                    APKBadge(name: name, package: metadata?.package ?? apk.info?.package ?? "", size: 64)
                    VStack(alignment: .leading, spacing: 4) {
                        Text(name).font(.title2.bold())
                        Text(apk.fileName)
                            .font(.subheadline).foregroundStyle(.secondary)
                            .lineLimit(2).truncationMode(.middle)
                    }
                }
                action
                if let explanation {
                    Text(explanation)
                        .font(.footnote)
                        .foregroundStyle(.secondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            .padding(.vertical, 6)
        }
    }

    @ViewBuilder private var action: some View {
        if isCurrentRun && converter.state.canStop {
            Button(role: .destructive) { converter.stop() } label: {
                Label("Stop", systemImage: "stop.fill").frame(maxWidth: .infinity)
            }
            .buttonStyle(.borderedProminent)
            .controlSize(.large)
        } else if isCurrentRun && converter.state == .running {
            ProgressView("Running…").frame(maxWidth: .infinity)
        } else if converter.requiresRestart && !converter.state.isBusy {
            Label("Restart Required", systemImage: "arrow.clockwise.circle").font(.headline)
        } else if report?.canAttemptLaunch == true {
            PrimaryButton(title: "Convert & Run", systemImage: "play.fill") {
                converter.run(apk: apk.url, display: true)
            }
            .disabled(converter.state.isBusy)
        }
    }
}

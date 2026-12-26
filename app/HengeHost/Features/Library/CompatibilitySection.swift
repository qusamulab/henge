import SwiftUI

struct CompatibilitySection: View {
    let report: APKCompatibilityReport
    let retry: () -> Void

    var body: some View {
        Section("Compatibility") {
            Label {
                Text(report.summary).font(.headline)
            } icon: {
                Image(systemName: statusIcon)
                    .foregroundStyle(!report.canAttemptLaunch ? Color.red : hasWarnings ? .orange : .green)
            }
            ShareLink(item: report.text) {
                Label("Share Compatibility Report", systemImage: "square.and.arrow.up")
            }
            if let failure = report.failure {
                Text(failure).foregroundStyle(.red)
                Button("Retry Checks", action: retry)
            }
            ForEach(report.checks) { check in
                LibraryCheckRow(check: check)
            }
            if let java = report.java { JavaCheckRow(java: java) }
            if report.metadata.hasDex {
                Text("Java and Kotlin activities use henge-vm and JNI. Android framework coverage is limited.")
                    .font(.footnote).foregroundStyle(.secondary)
            }
            Text(APKCompatibilityReport.disclaimer)
                .font(.footnote).foregroundStyle(.secondary)
        }
    }

    private var hasWarnings: Bool {
        report.checks.contains { !$0.unresolved.isEmpty } || report.java.map { !$0.missing.isEmpty || $0.error != nil } == true
    }

    private var statusIcon: String {
        if !report.canAttemptLaunch { return "exclamationmark.octagon" }
        return hasWarnings ? "exclamationmark.triangle" : "checkmark.circle"
    }
}

private struct JavaCheckRow: View {
    let java: JavaCompatibility
    /// The exported report has more.
    private static let limit = 100

    var body: some View {
        VStack(alignment: .leading, spacing: 5) {
            Text("Java").font(.footnote.monospaced())
            if java.missing.isEmpty {
                Text(java.summary).foregroundStyle(.secondary)
                if let error = java.error { Text(error).font(.caption).foregroundStyle(.secondary) }
            } else {
                DisclosureGroup(java.summary) {
                    ForEach(java.missing.prefix(Self.limit), id: \.self) { reference in
                        Text(reference)
                            .font(.caption.monospaced())
                            .frame(maxWidth: .infinity, alignment: .leading)
                            .textSelection(.enabled)
                    }
                    if java.missing.count > Self.limit {
                        Text("\(java.missing.count - Self.limit) more in the shared report").font(.caption).foregroundStyle(.secondary)
                    }
                }
                Text("The app may never use them. If it does, Java throws an error at that point.")
                    .font(.caption).foregroundStyle(.secondary)
            }
        }
    }
}

private struct LibraryCheckRow: View {
    let check: NativeCompatibility.Check

    var body: some View {
        VStack(alignment: .leading, spacing: 5) {
            Text(check.name).font(.footnote.monospaced())
            if let error = check.error {
                Text(error).foregroundStyle(.red)
            } else {
                ForEach(check.missing.indices, id: \.self) { index in
                    Text("Missing library: \(check.missing[index])").foregroundStyle(.red)
                }
                if check.unresolved.isEmpty {
                    Text(check.summary).foregroundStyle(.secondary)
                } else {
                    DisclosureGroup(check.summary) {
                        ForEach(check.unresolved.indices, id: \.self) { index in
                            let symbol = check.unresolved[index]
                            Text(symbol.description)
                                .font(.caption.monospaced())
                                .foregroundStyle(symbol.effect == .blocked ? Color.red : Color.primary)
                                .frame(maxWidth: .infinity, alignment: .leading)
                                .textSelection(.enabled)
                        }
                    }
                }
            }
        }
    }
}

import SwiftUI

struct APKDetailView: View {
    let apk: APKFile
    @EnvironmentObject private var converter: ConvertRunner
    @State private var metadata: APKMetadata?
    @State private var inspectionError: String?
    @State private var report: APKCompatibilityReport?

    @State private var retry = 0

    private var isCurrentRun: Bool { converter.apkURL == apk.url.resolvingSymlinksInPath().standardizedFileURL }

    var body: some View {
        List {
            APKLaunchSection(apk: apk, metadata: metadata, report: report, isCurrentRun: isCurrentRun)

            if let report {
                CompatibilitySection(report: report) { retry += 1 }
            } else if metadata != nil {
                Section("Compatibility") { ProgressView("Checking native libraries and Java code…") }
            }

            Section("APK Information") {
                if let metadata {
                    LabeledContent("Package", value: metadata.package)
                    LabeledContent("Version", value: metadata.versionDescription)
                    LabeledContent("Minimum SDK", value: metadata.minimumSDKDescription)
                    LabeledContent("Target SDK", value: metadata.targetSDKDescription)
                    LabeledContent("Architectures", value: metadata.architectureDescription)
                    if !metadata.launcherActivity.isEmpty {
                        LabeledContent("Launcher", value: metadata.launcherActivity)
                    }
                    if metadata.nativeActivity {
                        LabeledContent("NativeActivity", value: metadata.entryLibrary)
                    }
                } else if let inspectionError {
                    Label(inspectionError, systemImage: "exclamationmark.triangle")
                        .foregroundStyle(.secondary)
                    Button("Retry Inspection") { retry += 1 }
                } else {
                    ProgressView("Reading APK information…")
                }
            }

            if let crash = converter.previousCrash {
                Section("Previous Crash") {
                    Text(crash).font(.caption.monospaced()).textSelection(.enabled)
                    ShareLink(item: crash) { Label("Share Crash", systemImage: "square.and.arrow.up") }
                }
            }

            if let metadata {
                SavedDataSection(package: metadata.package, isRunning: converter.state.isBusy)
            }

            Section("File") {
                LabeledContent("Name", value: apk.fileName)
                LabeledContent("Size", value: apk.size.formatted(.byteCount(style: .file)))
                LabeledContent("Imported", value: apk.dateAdded.formatted(date: .long, time: .shortened))
            }

            if isCurrentRun && converter.state != .idle {
                Section("Result") {
                    Text(converter.logText)
                        .font(.caption.monospaced())
                        .textSelection(.enabled)
                    ShareLink(item: converter.logText) {
                        Label("Share Log", systemImage: "square.and.arrow.up")
                    }
                }
            }
        }
        .navigationTitle("APK Details")
        .navigationBarTitleDisplayMode(.inline)
        .onAppear { converter.refreshProcessState() }
        .toolbar {
            ToolbarItem(placement: .navigationBarTrailing) { FavoriteButton(apk: apk) }
        }
        .task(id: retry) { await inspect() }
    }

    @MainActor
    private func inspect() async {
        metadata = nil
        inspectionError = nil
        report = nil
        let url = apk.url
        let result = await Task.detached(priority: .userInitiated) {
            Result { try APKMetadata.read(from: url) }
        }.value
        guard !Task.isCancelled else { return }
        switch result {
        case .success(let value): metadata = value
        case .failure(let error): inspectionError = error.localizedDescription
        }
        guard let metadata else { return }
        let snapshot = await Task.detached(priority: .userInitiated) {
            APKCompatibilityReport(metadata: metadata, result: Result { try APKPreparation.prepare(url).compatibility },
                                   java: JavaCompatibility.check(url, metadata: metadata))
        }.value
        guard !Task.isCancelled else { return }
        report = snapshot
    }
}

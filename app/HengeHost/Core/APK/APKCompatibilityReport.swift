import Foundation

/// The exported snapshot deliberately omits file paths, signing details, crash records and logs.
struct APKCompatibilityReport: Sendable {
    let metadata: APKMetadata
    let checks: [NativeCompatibility.Check]
    let failure: String?
    let java: JavaCompatibility?
    let canAttemptLaunch: Bool
    let summary: String
    let text: String

    static let disclaimer = "Static checks cannot guarantee that the app will run. Unsupported functions stop the app if called."

    /// The exported text lists at most this many missing Java references.
    private static let javaLimit = 500

    init(metadata: APKMetadata, result: Result<NativeCompatibility, Error>, java: JavaCompatibility? = nil) {
        self.metadata = metadata
        self.java = java
        switch result {
        case .success(let native):
            checks = native.checks
            failure = nil
            canAttemptLaunch = metadata.executionIssue == nil && native.issues.isEmpty
            if !canAttemptLaunch {
                summary = "Launch blocked"
            } else if checks.contains(where: { !$0.unresolved.isEmpty }) {
                summary = "Unresolved symbols found"
            } else if java?.missing.isEmpty == false {
                summary = "Missing Java references found"
            } else {
                summary = "No static blockers found"
            }
        case .failure(let error):
            checks = []
            failure = error.localizedDescription
            canAttemptLaunch = false
            summary = "Native checks incomplete"
        }

        var lines = ["henge APK compatibility report", summary, ""]
        if !metadata.label.isEmpty { lines.append("App: \(metadata.label)") }
        lines += ["Package: \(metadata.package)", "Version: \(metadata.versionDescription)",
                  "Minimum SDK: \(metadata.minimumSDKDescription)", "Target SDK: \(metadata.targetSDKDescription)",
                  "Architectures: \(metadata.architectureDescription)", "DEX: \(metadata.hasDex ? "yes" : "no")"]
        if !metadata.launcherActivity.isEmpty { lines.append("Launcher: \(metadata.launcherActivity)") }
        if metadata.nativeActivity { lines.append("NativeActivity: \(metadata.entryLibrary)") }
        if let issue = metadata.executionIssue { lines.append("Blocked: \(issue)") }
        // Raw conversion errors can contain local paths. Only the screen shows their full text.
        if failure != nil { lines.append("Could not check native libraries.") }
        for check in checks {
            lines += ["", check.name]
            if check.error != nil {
                lines.append("Library conversion failed (blocks loading)")
                continue
            }
            lines.append(check.summary)
            lines += check.missing.map { "Missing library: \($0) (blocks loading)" }
            lines += check.unresolved.map(\.description)
        }
        if let java {
            lines += ["", "Java", java.summary]
            lines += java.missing.prefix(Self.javaLimit)
            if java.missing.count > Self.javaLimit { lines.append("… and \(java.missing.count - Self.javaLimit) more") }
        }
        lines += ["", Self.disclaimer]
        text = lines.joined(separator: "\n")
    }
}

extension APKMetadata {
    var versionDescription: String {
        if versionName.isEmpty && versionCode == 0 { return "Not specified" }
        if versionName.isEmpty { return String(versionCode) }
        return "\(versionName) (\(versionCode))"
    }
    var minimumSDKDescription: String { minSDK > 0 ? String(minSDK) : "Not specified" }
    var targetSDKDescription: String { targetSDK > 0 ? String(targetSDK) : "Not specified" }
    var architectureDescription: String {
        architectures.isEmpty ? "No native libraries" : architectures.joined(separator: ", ")
    }
}

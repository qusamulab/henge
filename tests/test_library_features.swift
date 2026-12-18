import Foundation

extension LibraryTests {
    static func checkCatalog(sample: URL, labels: URL, root: URL) async throws {
        let directory = root.appendingPathComponent("catalog", isDirectory: true)
        let library = APKLibrary(directory: directory)
        let malformed = root.appendingPathComponent("fallback.apk")
        try archive(at: malformed, entries: ["AndroidManifest.xml": try manifest(in: labels),
                                            "resources.arsc": Data([2, 0, 12, 0, 255, 255, 255, 255])], in: root)
        let metadata = try APKMetadata.read(from: labels)
        check(metadata.label == "Henge Café", "default label resolved through a resource alias")
        check(try APKMetadata.read(from: malformed).label.isEmpty, "unreadable resources allow a filename fallback")

        await library.importFiles(from: [sample, labels, labels, malformed])
        let order = APKSortOrder.name
        let matches = order.files(in: library.apks, matching: "  CAFÉ ")
        check(matches.map(\.fileName) == ["labels 2.apk", "labels.apk"].sorted {
            $0.localizedStandardCompare($1) == .orderedAscending
        }, "search uses the resolved app name, with filename ties sorted naturally")
        check(order.files(in: library.apks, matching: "DEV.HENGE.LABELS").count == 3,
              "package search includes APKs without a label")
        check(order.files(in: library.apks, matching: "fallback.apk").first?.displayName == "fallback",
              "missing label uses the filename")
        guard let selected = matches.first else { return }
        library.toggleFavorite(selected)
        let reopened = APKLibrary(directory: directory)
        await reopened.refresh()
        let filtered = order.files(in: reopened.apks, matching: "dev.henge.labels", favorites: reopened.favorites)
        check(filtered.map(\.url) == [selected.url] && filtered.first?.displayName == metadata.label,
              "favorites persist across restarts and distinguish duplicate imports")
        check(order.files(in: reopened.apks, matching: "sample", favorites: reopened.favorites).isEmpty,
              "search intersects the favorites filter")
        reopened.toggleFavorite(selected)
        check(APKLibrary(directory: directory).favorites.isEmpty, "removing a favorite persists")
        reopened.toggleFavorite(selected)
        reopened.delete(filtered)
        await reopened.importFiles(from: [labels])
        check(reopened.favorites.isEmpty && APKLibrary(directory: directory).favorites.isEmpty,
              "deleting a favorite clears it before reusing its filename")
        try Data("not an APK".utf8).write(to: selected.url)
        await reopened.refresh()
        check(reopened.apks.first { $0.url == selected.url }?.info == nil &&
              order.files(in: reopened.apks, matching: selected.fileName).count == 1,
              "changed files discard stale metadata and remain searchable by filename")
    }

    static func checkReports(metadata: APKMetadata, prepared: APKPreparation.Prepared) {
        let report = APKCompatibilityReport(metadata: metadata, result: .success(prepared.compatibility))
        check(report.canAttemptLaunch && report.text.contains("dev.henge.sample") &&
              report.text.contains("1.2.3 (7)") && report.text.contains("libadd.so") &&
              !report.text.contains(prepared.directory.path), "report includes metadata and static results without cache paths")
        typealias Library = APKPreparation.Library
        let main = Library(name: "libmain.so", needed: ["alias.so", "libc.so"], imports: [
            .init(name: "indirect", weak: false, type: 1),
            .init(name: "missing_call", weak: false, type: 2),
            .init(name: "optional_data", weak: true, type: 1)
        ])
        let bridge = Library(name: "libbridge.so", soname: "alias.so", needed: ["libend.so"])
        let end = Library(name: "libend.so", needed: ["libmain.so"], exports: ["indirect"])
        let native = NativeCompatibility([main, bridge, end])
        let warnings = APKCompatibilityReport(metadata: metadata, result: .success(native))
        check(warnings.canAttemptLaunch && native.checks.first?.unresolved.count == 2 &&
              warnings.text.contains("missing_call (stops if called)") && warnings.text.contains("optional_data (weak)") &&
              !warnings.text.contains("indirect"), "transitive exports, aliases, dependency cycles and non-blocking warnings")
        let bad = Library(name: "libbad.so", needed: ["absent.so"],
                          imports: [.init(name: "required_data", weak: false, type: 1)])
        let failed = Library(name: "libfailed.so", error: "failed to convert /private/temporary/input.so")
        let blocked = APKCompatibilityReport(metadata: metadata, result: .success(NativeCompatibility([bad, failed])))
        check(!blocked.canAttemptLaunch && blocked.text.contains("absent.so") &&
              blocked.text.contains("required_data (blocks loading)") && blocked.text.contains("libfailed.so") &&
              !blocked.text.contains("/private/"), "report distinguishes blocked loads and omits raw converter errors")
        let incomplete = APKCompatibilityReport(metadata: metadata, result: .failure(
            APKPreparation.PreparationError(message: "/private/failed.apk")))
        check(!incomplete.canAttemptLaunch && incomplete.failure != nil && !incomplete.text.contains("/private/"),
              "incomplete inspection fails closed without exporting a local error path")
    }
}

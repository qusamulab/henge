import SwiftUI

/// The size of what the app has stored, and a way to delete it.
struct SavedDataSection: View {
    let package: String
    let isRunning: Bool
    private let data = SavedData()
    @State private var size: Int64 = 0
    @State private var confirming = false
    @State private var error: String?

    var body: some View {
        Section {
            LabeledContent("Saved Data", value: size > 0 ? size.formatted(.byteCount(style: .file)) : "None")
                .task(id: isRunning) { await measure() }
            if size > 0 {
                Button("Delete Saved Data", role: .destructive) { confirming = true }
                    .disabled(isRunning)
                    .confirmationDialog("Delete the saved data of \(package)?", isPresented: $confirming, titleVisibility: .visible) {
                        Button("Delete Saved Data", role: .destructive, action: delete)
                    } message: {
                        Text("Saved games and settings are removed. This cannot be undone.")
                    }
            }
            if let error { Text(error).foregroundStyle(.red) }
        }
    }

    private func measure() async {
        let data = data, package = package
        size = await Task.detached(priority: .utility) { data.size(of: package) }.value
    }

    private func delete() {
        do {
            try data.delete(package)
            error = nil
        } catch {
            self.error = "Could not delete the saved data: \(error.localizedDescription)"
        }
        Task { await measure() }
    }
}

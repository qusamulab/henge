import SwiftUI
import UniformTypeIdentifiers

/// Import the developer identity (.p12) used to sign converted libraries.
struct SigningView: View {
    @State private var summary = SigningStore.storedSummary()
    @State private var confirmingRemoval = false
    @State private var importing = false
    @State private var pending: Data?
    @State private var password = ""
    @State private var error: String?

    var body: some View {
        NavigationStack {
            List {
                Section {
                    HStack(spacing: 14) {
                        Image(systemName: summary == nil ? "signature" : "checkmark.seal.fill")
                            .font(.largeTitle)
                            .foregroundStyle(summary == nil ? Color.accentColor : .green)
                            .accessibilityHidden(true)
                        VStack(alignment: .leading, spacing: 4) {
                            Text(summary == nil ? "No identity imported" : "Signing identity")
                                .font(.headline)
                            Text(summary ?? "Use the Apple Development identity that signed henge.")
                                .font(.subheadline).foregroundStyle(.secondary)
                        }
                    }
                    .padding(.vertical, 6)
                    PrimaryButton(title: summary == nil ? "Import .p12" : "Replace Identity",
                                  systemImage: "square.and.arrow.down") {
                        importing = true
                    }
                } footer: {
                    Text("The identity and password stay in this device’s Keychain. Only run APKs you trust.")
                }
                Section("Set up signing") {
                    Label("Export your certificate and private key as a .p12 file from Keychain Access on your Mac.",
                          systemImage: "1.circle")
                    Label("Import the file here and enter its password.", systemImage: "2.circle")
                    Label("Delete any remaining copies of the exported file.", systemImage: "3.circle")
                }
                .font(.callout)
                if summary != nil {
                    Section {
                        Button(role: .destructive) { confirmingRemoval = true } label: {
                            Label("Remove Identity", systemImage: "trash")
                        }
                        .confirmationDialog("Remove the signing identity?", isPresented: $confirmingRemoval,
                                            titleVisibility: .visible) {
                            Button("Remove Identity", role: .destructive) {
                                SigningStore.remove()
                                summary = nil
                            }
                        } message: {
                            Text("This removes the identity and password from this device’s Keychain. You’ll need the .p12 to import it again.")
                        }
                    }
                }
            }
            .navigationTitle("Signing")
            .onAppear { if summary != nil { SigningStore.removeImportedCopies() } }
            .fileImporter(isPresented: $importing, allowedContentTypes: [.pkcs12]) { result in
                switch result {
                case .success(let url):
                    let scoped = url.startAccessingSecurityScopedResource()
                    defer { if scoped { url.stopAccessingSecurityScopedResource() } }
                    do { pending = try Data(contentsOf: url) } catch { self.error = error.localizedDescription }
                case .failure(let e): error = e.localizedDescription
                }
            }
            .alert("Import Signing Identity", isPresented: Binding(get: { pending != nil }, set: { if !$0 { pending = nil; password = "" } })) {
                SecureField("Password of the .p12", text: $password)
                Button("Import") { save() }
                Button("Cancel", role: .cancel) {}
            }
            .alert("Import Failed", isPresented: Binding(get: { error != nil }, set: { if !$0 { error = nil } })) {
                Button("OK", role: .cancel) {}
            } message: { Text(error ?? "") }
        }
    }

    private func save() {
        guard let data = pending else { return }
        defer { pending = nil; password = "" }
        do {
            try SigningStore.save(p12: data, password: password)
            summary = SigningStore.storedSummary()
        } catch {
            self.error = error.localizedDescription
        }
    }
}

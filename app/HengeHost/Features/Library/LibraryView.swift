import SwiftUI

struct LibraryView: View {
    @EnvironmentObject private var library: APKLibrary
    @Environment(\.dynamicTypeSize) private var typeSize
    @State private var showingImporter = false
    @State private var favoritesOnly = false
    @State private var searchText = ""
    @State private var pendingDeletion: APKFile?
    @AppStorage("library.sortOrder") private var order: APKSortOrder = .newest

    var body: some View {
        NavigationStack {
            Group {
                if library.apks.isEmpty {
                    LibraryWelcome { showingImporter = true }
                        .disabled(library.importing)
                } else {
                    catalog
                        .searchable(text: $searchText, prompt: "App, package or filename")
                        .autocorrectionDisabled()
                        .textInputAutocapitalization(.never)
                        .refreshable { await library.refresh() }
                        .toolbar { libraryToolbar }
                }
            }
            .navigationTitle("Library")
            .navigationDestination(for: APKFile.self) { APKDetailView(apk: $0) }
            .safeAreaInset(edge: .bottom) {
                if let progress = library.progress {
                    ImportStatus(progress: progress)
                }
            }
            .fileImporter(isPresented: $showingImporter, allowedContentTypes: [.apk],
                          allowsMultipleSelection: true) { result in
                switch result {
                case .success(let urls):
                    Task {
                        if await library.importFiles(from: urls) > 0 {
                            favoritesOnly = false
                            searchText = ""
                        }
                    }
                case .failure(let error): library.lastError = error.localizedDescription
                }
            }
            .alert("Remove APK?", isPresented: Binding(
                get: { pendingDeletion != nil }, set: { if !$0 { pendingDeletion = nil } }
            ), presenting: pendingDeletion) { file in
                Button("Remove", role: .destructive) { library.delete([file]) }
                Button("Cancel", role: .cancel) {}
            } message: { file in
                Text("Remove \(file.fileName) from the library? Saved app data will stay on this device.")
            }
            .alert("Library Error", isPresented: Binding(
                get: { library.lastError != nil }, set: { if !$0 { library.lastError = nil } }
            )) {
                Button("OK", role: .cancel) {}
            } message: { Text(library.lastError ?? "") }
            .task { await library.refresh() }
        }
    }

    private var catalog: some View {
        let files = order.files(in: library.apks, matching: searchText,
                                favorites: favoritesOnly ? library.favorites : nil)
        return List {
            if typeSize.isAccessibilitySize {
                Toggle("Favorites only", isOn: $favoritesOnly)
            } else {
                Picker("Filter APKs", selection: $favoritesOnly) {
                    Text("All APKs (\(library.apks.count))").tag(false)
                    Text("Favorites (\(library.favorites.count))").tag(true)
                }
                .pickerStyle(.segmented)
                .listRowBackground(Color.clear)
                .listRowInsets(EdgeInsets())
                .listRowSeparator(.hidden)
            }

            if files.isEmpty {
                emptyResults
                    .listRowBackground(Color.clear)
            } else {
                Section {
                    ForEach(files) { apk in
                        NavigationLink(value: apk) {
                            APKRow(apk: apk, favorite: library.favorites.contains(apk.key))
                        }
                        .swipeActions(edge: .leading) { FavoriteButton(apk: apk).tint(.orange) }
                        .swipeActions(edge: .trailing, allowsFullSwipe: false) { removeButton(apk) }
                        .contextMenu {
                            FavoriteButton(apk: apk)
                            removeButton(apk)
                        }
                    }
                } header: {
                    let layout = typeSize.isAccessibilitySize
                        ? AnyLayout(VStackLayout(alignment: .leading)) : AnyLayout(HStackLayout())
                    layout {
                        Text(order.title)
                        if !typeSize.isAccessibilitySize { Spacer() }
                        Text(files.reduce(Int64(0)) { $0 + $1.size }.formatted(.byteCount(style: .file)))
                    }
                    .textCase(nil)
                }
            }
        }
        .scrollDismissesKeyboard(.immediately)
    }

    @ViewBuilder private var emptyResults: some View {
        if library.indexing {
            ProgressView("Reading app names…").frame(maxWidth: .infinity)
        } else if favoritesOnly && library.favorites.isEmpty {
            EmptyStateView(title: "No Favorites Yet", systemImage: "star",
                           message: "Swipe right on an APK or tap the star in its details.") {
                Button("Show All APKs") { favoritesOnly = false }
            }
        } else {
            EmptyStateView(title: "No Matching APKs", systemImage: "magnifyingglass",
                           message: "Try a different app name, package or filename.") {
                Button("Clear Search") { searchText = "" }
            }
        }
    }

    private func removeButton(_ apk: APKFile) -> some View {
        Button(role: .destructive) {
            pendingDeletion = apk
        } label: {
            Label("Remove", systemImage: "trash")
        }
    }

    @ToolbarContentBuilder private var libraryToolbar: some ToolbarContent {
        ToolbarItemGroup(placement: .navigationBarTrailing) {
            Menu {
                Picker("Sort APKs", selection: $order) {
                    ForEach(APKSortOrder.allCases, id: \.self) { order in
                        Text(order.title).tag(order)
                    }
                }
            } label: {
                Label("Sort APKs", systemImage: "arrow.up.arrow.down")
            }
            Button {
                showingImporter = true
            } label: {
                Label("Import APK", systemImage: "plus")
            }
            .disabled(library.importing)
        }
    }
}

private struct LibraryWelcome: View {
    let onImport: () -> Void

    var body: some View {
        ScrollView {
            VStack(spacing: 16) {
                Image("LibraryArt")
                    .resizable().scaledToFit()
                    .clipShape(RoundedRectangle(cornerRadius: 22, style: .continuous))
                    .accessibilityHidden(true)
                    .padding(.bottom, 12)
                Text("Import your first APK")
                    .font(.title2.bold())
                Text("See what’s inside an Android app and check its compatibility before you run it.")
                    .foregroundStyle(.secondary)
                    .padding(.horizontal, 10)
                PrimaryButton(title: "Import APK", systemImage: "square.and.arrow.down", action: onImport)
                    .padding(.top, 6)
                Text("Only run APKs you trust. They share henge’s access to files and signing credentials.")
                    .font(.footnote).foregroundStyle(.secondary)
            }
            .multilineTextAlignment(.center)
            .frame(maxWidth: 500)
            .padding(24)
            .frame(maxWidth: .infinity)
        }
    }
}

private struct ImportStatus: View {
    let progress: APKLibrary.ImportProgress

    var body: some View {
        HStack(spacing: 14) {
            ProgressView()
            VStack(alignment: .leading, spacing: 3) {
                Text("Importing \(progress.position) of \(progress.total)").font(.subheadline.bold())
                Text(progress.fileName).font(.footnote).foregroundStyle(.secondary)
                    .lineLimit(1).truncationMode(.middle)
            }
            Spacer()
        }
        .padding()
        .background(.bar)
        .accessibilityElement(children: .combine)
    }
}

#Preview("Empty library") {
    NavigationStack { LibraryWelcome {}.navigationTitle("Library") }
}

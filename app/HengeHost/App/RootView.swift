import SwiftUI

struct RootView: View {
    @EnvironmentObject private var converter: ConvertRunner
    enum Tab: String { case library, signing, diagnostics }

    /// Launch with `-initialTab diagnostics` to open on the Diagnostics tab (used for screenshots).
    @State private var tab: Tab = UserDefaults.standard.string(forKey: "initialTab").flatMap(Tab.init) ?? .library

    var body: some View {
        TabView(selection: $tab) {
            LibraryView()
                .tabItem { Label("Library", systemImage: "square.stack.3d.up") }
                .tag(Tab.library)
            SigningView()
                .tabItem { Label("Signing", systemImage: "signature") }
                .tag(Tab.signing)
            DiagnosticsView()
                .tabItem { Label("Diagnostics", systemImage: "stethoscope") }
                .tag(Tab.diagnostics)
        }
        .tint(Color("Vermilion"))
        .fullScreenCover(isPresented: Binding(get: { converter.presenting }, set: { if !$0 { converter.stop() } })) {
            GameScreen(runner: converter)
        }
    }
}

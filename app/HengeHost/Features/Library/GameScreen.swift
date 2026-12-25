import SwiftUI

/// Full-screen host for a running guest.
struct GameScreen: View {
    @ObservedObject var runner: ConvertRunner
    @StateObject private var recorder = ScreenRecorder()

    var body: some View {
        ZStack(alignment: .topLeading) {
            GameSurface(runner: runner).ignoresSafeArea()
            HStack {
                Spacer()
                Button {
                    recorder.toggle()
                } label: {
                    Image(systemName: recorder.recording ? "stop.circle.fill" : "record.circle")
                        .accessibilityLabel(recorder.recording ? "Stop Recording" : "Record Screen")
                        .font(.title)
                        .foregroundStyle(recorder.recording ? .red : .white.opacity(0.8))
                        .shadow(radius: 3)
                        .padding(16)
                }
            }
            HStack(spacing: 0) {
                overlayButton("Close", systemImage: "xmark.circle.fill") { runner.stop() }
                overlayButton("Back", systemImage: "chevron.backward.circle.fill") { runner.pressBack() }
            }
        }
        .overlay(alignment: .bottom) {
            if let message = recorder.message {
                Text(message)
                    .font(.callout)
                    .padding()
                    .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 14))
                    .padding()
                    .task(id: message) {
                        do { try await Task.sleep(for: .seconds(4)) } catch { return }
                        recorder.clearMessage()
                    }
            }
        }
        .statusBarHidden()
    }

    private func overlayButton(_ title: String, systemImage: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Label(title, systemImage: systemImage)
                .labelStyle(.iconOnly)
                .font(.title)
                .foregroundStyle(.white.opacity(0.8))
                .shadow(radius: 3)
                .padding(16)
        }
    }
}

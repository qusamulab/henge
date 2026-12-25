import Foundation
import ReplayKit

/// Records the screen (and the app's audio) to Documents/henge-capture.mp4 with ReplayKit.
@MainActor
final class ScreenRecorder: ObservableObject {
    @Published private(set) var recording = false
    @Published private(set) var message: String?

    static var outputURL: URL {
        FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("henge-capture.mp4")
    }

    func clearMessage() { message = nil }

    func toggle() {
        let recorder = RPScreenRecorder.shared()
        if recording {
            try? FileManager.default.removeItem(at: Self.outputURL)
            recorder.stopRecording(withOutput: Self.outputURL) { [weak self] error in
                DispatchQueue.main.async {
                    self?.recording = false
                    self?.message = error.map { "Recording failed: \($0.localizedDescription)" } ?? "Saved henge-capture.mp4"
                }
            }
        } else {
            recorder.isMicrophoneEnabled = false
            recorder.startRecording { [weak self] error in
                DispatchQueue.main.async {
                    self?.recording = error == nil
                    self?.message = error.map { "Could not record: \($0.localizedDescription)" }
                }
            }
        }
    }
}

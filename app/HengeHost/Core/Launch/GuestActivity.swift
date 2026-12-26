import Foundation

/// Pixel dimensions and the display supplied by GameScreen. Headless launches omit the surface.
struct GuestSurface: @unchecked Sendable {
    let display: GameDisplay
    let width: Int32
    let height: Int32

    var layer: UnsafeMutableRawPointer { Unmanaged.passUnretained(display.surface).toOpaque() }
}

private func guestDisplay(_ user: UnsafeMutableRawPointer?) -> GameDisplay {
    Unmanaged<GameDisplay>.fromOpaque(user!).takeUnretainedValue()
}

/// Everything needed to start the selected Activity, possibly after its window appears.
enum GuestLaunch: Equatable, @unchecked Sendable {
    case native(image: OpaquePointer, dataPath: String, apkPath: String)
    case java(apkPath: String)

    func start(on surface: GuestSurface? = nil) throws -> RunningGuest {
        var error = [CChar](repeating: 0, count: 512)
        switch self {
        case let .native(image, dataPath, apkPath):
            let activity = dataPath.withCString { data in
                apkPath.withCString { apk in
                    // Zero dimensions select the NativeActivity host's placeholder window.
                    var options = henge_activity_opts(data_path: data, apk_path: apk, layer: surface?.layer,
                                                      width: surface?.width ?? 0, height: surface?.height ?? 0)
                    return henge_activity_start(image, &options, &error, error.count)
                }
            }
            guard let activity else {
                throw StartError(message: "henge_activity_start: \(String(cString: error))")
            }
            return .native(activity)

        case let .java(apkPath):
            let host = apkPath.withCString { apk in
                var options = vm_host_opts()
                options.apk_path = apk
                options.layer = surface?.layer
                options.width = surface?.width ?? 640
                options.height = surface?.height ?? 480
                if let display = surface?.display {
                    options.density = Float(display.scale)
                    // Never released: threads of a guest that cannot be unloaded may outlive the game screen,
                    // and a process runs only one guest.
                    options.user = Unmanaged.passRetained(display).toOpaque()
                    options.present = { _, plane, pixels, width, height, user in
                        guestDisplay(user).present(plane: Int(plane), pixels: pixels, width: Int(width), height: Int(height))
                    }
                    options.place_surface = { _, x, y, width, height, user in
                        guestDisplay(user).place(x: x, y: y, width: width, height: height)
                    }
                }
                options.log = { priority, tag, message, _ in henge_log_message(priority, tag, message) }
                return vm_host_start(&options, &error, error.count)
            }
            guard let host else {
                throw StartError(message: "vm_host_start: \(String(cString: error))")
            }
            return .java(host)
        }
    }

    private struct StartError: LocalizedError {
        let message: String
        var errorDescription: String? { message }
    }
}

/// The handle and its host API stay paired for the entire Activity lifecycle.
enum RunningGuest: Equatable, @unchecked Sendable {
    case native(OpaquePointer)
    case java(OpaquePointer)

    func startMessage(on surface: GuestSurface? = nil) -> String {
        let dimensions = surface.map { "\($0.width)x\($0.height) surface" }
        switch self {
        case .native: return "henge_activity_start (\(dimensions ?? "ANativeActivity_onCreate returned, android_main is running"))"
        case .java: return "vm_host_start (\(dimensions ?? "launcher Activity is running"))"
        }
    }

    func resize(width: Int32, height: Int32) {
        switch self {
        case .native(let activity): henge_activity_resize(activity, width, height)
        case .java(let host): vm_host_resize(host, width, height)
        }
    }

    func touch(_ phase: henge_touch_phase, id: Int32, x: Float, y: Float) {
        switch self {
        case .native(let activity): henge_activity_touch(activity, phase, id, x, y)
        case .java(let host): vm_host_touch(host, Int32(phase.rawValue), id, x, y)
        }
    }

    /// `code` is an Android key code (`henge_key_code` or `HENGE_KEY_BACK`).
    func key(_ code: Int32, down: Bool) {
        switch self {
        case .native(let activity): henge_activity_key(activity, code, down ? 1 : 0)
        case .java(let host): vm_host_key(host, code, down ? 1 : 0)
        }
    }

    func padButton(_ pad: Int32, code: Int32, down: Bool) {
        switch self {
        case .native(let activity): henge_activity_pad_button(activity, pad, code, down ? 1 : 0)
        case .java(let host): vm_host_pad_button(host, pad, code, down ? 1 : 0)
        }
    }

    /// `axes` is indexed by `henge_pad_axis`.
    func padAxes(_ pad: Int32, _ axes: [Float]) {
        switch self {
        case .native(let activity): henge_activity_pad_axes(activity, pad, axes)
        case .java(let host): vm_host_pad_axes(host, pad, axes)
        }
    }

    /// The guest closed itself (Back, `finish()`, or an uncaught exception); it still has to be stopped.
    var hasFinished: Bool {
        switch self {
        case .native(let activity): return henge_activity_finished(activity) != 0
        case .java(let host): return vm_host_running(host) == 0
        }
    }

    func stop() {
        switch self {
        case .native(let activity): henge_activity_stop(activity)
        case .java(let host): vm_host_stop(host)
        }
    }
}

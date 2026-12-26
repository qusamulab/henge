import Combine
import Foundation
import GameController

/// What a controller's buttons, sticks and triggers are doing, in Android's terms.
struct GamepadState: Equatable, CustomStringConvertible {
    enum Change: Equatable {
        case button(code: Int32, down: Bool) // KEYCODE_BUTTON_*
        case axes([Float])                   // all of them, indexed by henge_pad_axis
    }

    var buttons: Set<Int32> = []
    var axes = [Float](repeating: 0, count: Int(HENGE_PAD_AXES.rawValue))

    init() {}

    init(_ pad: GCExtendedGamepad) {
        let codes: [(GCControllerButtonInput?, Int32)] = [
            (pad.buttonA, 96), (pad.buttonB, 97), (pad.buttonX, 99), (pad.buttonY, 100),
            (pad.leftShoulder, 102), (pad.rightShoulder, 103), (pad.leftThumbstickButton, 106), (pad.rightThumbstickButton, 107),
            (pad.buttonMenu, 108), (pad.buttonOptions, 109), (pad.buttonHome, 110)
        ]
        for case let (button?, code) in codes where button.isPressed { buttons.insert(code) }
        // The triggers are axes, and buttons as well when more than half pressed.
        if pad.leftTrigger.value > 0.5 { buttons.insert(104) }
        if pad.rightTrigger.value > 0.5 { buttons.insert(105) }

        // Android's y axes point down.
        set(HENGE_PAD_LX, pad.leftThumbstick.xAxis.value)
        set(HENGE_PAD_LY, -pad.leftThumbstick.yAxis.value)
        set(HENGE_PAD_RX, pad.rightThumbstick.xAxis.value)
        set(HENGE_PAD_RY, -pad.rightThumbstick.yAxis.value)
        set(HENGE_PAD_LT, pad.leftTrigger.value)
        set(HENGE_PAD_RT, pad.rightTrigger.value)
        set(HENGE_PAD_HAT_X, pad.dpad.xAxis.value.rounded())
        set(HENGE_PAD_HAT_Y, -pad.dpad.yAxis.value.rounded())
    }

    private static let names: [Int32: String] = [96: "A", 97: "B", 99: "X", 100: "Y", 102: "L1", 103: "R1", 104: "L2", 105: "R2",
                                                 106: "L3", 107: "R3", 108: "Start", 109: "Select", 110: "Mode"]

    var description: String {
        let held = buttons.sorted().compactMap { Self.names[$0] }
        func stick(_ x: henge_pad_axis, _ y: henge_pad_axis) -> String {
            String(format: "%.1f, %.1f", axes[Int(x.rawValue)], axes[Int(y.rawValue)])
        }
        return "L \(stick(HENGE_PAD_LX, HENGE_PAD_LY))  R \(stick(HENGE_PAD_RX, HENGE_PAD_RY))  "
            + "D-pad \(stick(HENGE_PAD_HAT_X, HENGE_PAD_HAT_Y))  \(held.isEmpty ? "no buttons" : held.joined(separator: " "))"
    }

    private mutating func set(_ axis: henge_pad_axis, _ value: Float) { axes[Int(axis.rawValue)] = value }

    /// What leads from this state to `next`: releases, presses, then the axes.
    func changes(to next: GamepadState) -> [Change] {
        buttons.subtracting(next.buttons).sorted().map { .button(code: $0, down: false) }
            + next.buttons.subtracting(buttons).sorted().map { .button(code: $0, down: true) }
            + (axes == next.axes ? [] : [.axes(next.axes)])
    }
}

/// Assigns up to four game controllers to Android's input devices and reports what changes on them.
@MainActor
final class GamepadInput: ObservableObject {
    /// Observable by itself, so that a moving stick only redraws the views that show it.
    final class Pad: ObservableObject, Identifiable {
        let id: Int
        let name: String
        fileprivate let controller: GCController
        @Published fileprivate(set) var state = GamepadState()

        fileprivate init(id: Int, name: String, controller: GCController) {
            self.id = id
            self.name = name
            self.controller = controller
        }
    }

    @Published private(set) var pads: [Pad] = []
    var onChange: ((Int32, GamepadState.Change) -> Void)?
    private var observers: [NSObjectProtocol] = []

    init() {
        let center = NotificationCenter.default
        observers = [
            center.addObserver(forName: .GCControllerDidConnect, object: nil, queue: .main) { [weak self] note in
                guard let controller = note.object as? GCController else { return }
                MainActor.assumeIsolated { self?.connect(controller) }
            },
            center.addObserver(forName: .GCControllerDidDisconnect, object: nil, queue: .main) { [weak self] note in
                guard let controller = note.object as? GCController else { return }
                MainActor.assumeIsolated { self?.disconnect(controller) }
            }
        ]
        GCController.controllers().forEach(connect)
    }

    deinit { observers.forEach(NotificationCenter.default.removeObserver) }

    func connect(_ controller: GCController) {
        guard let gamepad = controller.extendedGamepad, !pads.contains(where: { $0.controller === controller }),
              let slot = (0..<Int(HENGE_PADS)).first(where: { slot in !pads.contains { $0.id == slot } }) else { return }
        let name = controller.vendorName ?? "Controller"
        let pad = Pad(id: slot, name: name, controller: controller)
        pads.append(pad)
        henge_pad_connect(Int32(slot), name)
        // The buttons belong to the game, not to iOS's screenshot and overlay gestures.
        gamepad.buttonMenu.preferredSystemGestureState = .disabled
        gamepad.buttonOptions?.preferredSystemGestureState = .disabled
        gamepad.valueChangedHandler = { [weak self, weak pad] gamepad, _ in
            let state = GamepadState(gamepad)
            MainActor.assumeIsolated { // handlers run on the main queue
                if let pad { self?.update(pad, to: state) }
            }
        }
        update(pad, to: GamepadState(gamepad))
    }

    func disconnect(_ controller: GCController) {
        guard let pad = pads.first(where: { $0.controller === controller }) else { return }
        controller.extendedGamepad?.valueChangedHandler = nil
        update(pad, to: GamepadState()) // nothing stays pressed
        pads.removeAll { $0.id == pad.id }
        henge_pad_connect(Int32(pad.id), nil)
    }

    private func update(_ pad: Pad, to state: GamepadState) {
        let changes = pad.state.changes(to: state)
        guard !changes.isEmpty else { return }
        pad.state = state
        for change in changes { onChange?(Int32(pad.id), change) }
    }
}

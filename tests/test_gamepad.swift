import Foundation
import GameController

/// The mapping from GameController to Android, with controllers that exist only in this process.
@main
@MainActor
struct GamepadTests {
    private static var failures = 0

    static func check(_ condition: Bool, _ message: String) {
        print("\(condition ? "PASS" : "FAIL")  \(message)")
        if !condition { failures += 1 }
    }

    static func name(_ pad: Int32) -> String? {
        var name = [CChar](repeating: 0, count: Int(HENGE_PAD_NAME))
        return henge_pad_name(pad, &name) != 0 ? String(cString: name) : nil
    }

    static func main() {
        let controller = GCController.withExtendedGamepad()
        let pad = controller.extendedGamepad!
        check(GamepadState(pad) == GamepadState(), "an untouched controller is at rest")

        pad.buttonA.setValue(1)
        pad.leftTrigger.setValue(0.25)
        pad.rightTrigger.setValue(1)
        pad.leftThumbstick.setValueForXAxis(0.5, yAxis: 1)
        pad.rightThumbstick.setValueForXAxis(-1, yAxis: -0.5)
        pad.dpad.setValueForXAxis(-1, yAxis: 1)
        let state = GamepadState(pad)
        check(state.buttons == [96, 105], "A is KEYCODE_BUTTON_A, a pressed right trigger is KEYCODE_BUTTON_R2: \(state.buttons)")
        check(state.axes == [0.5, -1, -1, 0.5, 0.25, 1, -1, -1], "y axes point down: \(state.axes)")
        check(GamepadState().changes(to: state) == [.button(code: 96, down: true), .button(code: 105, down: true), .axes(state.axes)],
              "a change reports buttons and all axes")
        check(state.changes(to: state).isEmpty, "an unchanged state reports nothing")
        var released = state
        released.buttons = [97]
        check(state.changes(to: released) == [.button(code: 96, down: false), .button(code: 105, down: false), .button(code: 97, down: true)],
              "releases come before presses")

        let input = GamepadInput()
        let base = input.pads.count // real controllers of this Mac
        var changes: [(Int32, GamepadState.Change)] = []
        input.onChange = { changes.append(($0, $1)) }
        input.connect(controller)
        input.connect(controller)
        guard base < Int(HENGE_PADS), let slot = input.pads.last?.id else { return finish() }
        check(input.pads.count == base + 1 && name(Int32(slot)) != nil, "a controller is registered once, under its name")
        check(changes.contains { $0 == (Int32(slot), .button(code: 96, down: true)) }, "buttons already held are reported")
        changes = []
        let others = (0..<4).map { _ in GCController.withExtendedGamepad() }
        others.forEach(input.connect)
        check(input.pads.count == Int(HENGE_PADS), "at most \(HENGE_PADS) controllers")
        input.disconnect(controller)
        check(changes.contains { $0 == (Int32(slot), .button(code: 96, down: false)) }
              && changes.contains { $0 == (Int32(slot), .axes(GamepadState().axes)) } && name(Int32(slot)) == nil,
              "disconnecting releases everything and frees the slot")
        input.connect(others[3])
        check(input.pads.last?.id == slot, "the next controller takes the free slot")
        finish()
    }

    static func finish() {
        print("\(failures == 0 ? "PASS" : "FAIL"): test_gamepad (\(failures) failures)")
        exit(failures == 0 ? 0 : 1)
    }
}

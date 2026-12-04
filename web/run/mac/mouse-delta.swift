// Posts relative mouse motion as a real mouse does, with the delta fields set. Under pointer lock the
// cursor does not move, and Chrome reads these fields for movementX and movementY.
//   swiftc -O mouse-delta.swift -o mouse-delta && ./mouse-delta <dx> <dy> <count>
// The calling app needs the macOS Accessibility permission.
import CoreGraphics
import Foundation

let args = CommandLine.arguments
guard args.count == 4, let dx = Int64(args[1]), let dy = Int64(args[2]), let count = Int(args[3]) else {
    FileHandle.standardError.write("usage: mouse-delta <dx> <dy> <count>\n".data(using: .utf8)!)
    exit(2)
}
for _ in 0..<count {
    let position = CGEvent(source: nil)?.location ?? .zero
    guard let event = CGEvent(mouseEventSource: nil, mouseType: .mouseMoved, mouseCursorPosition: position, mouseButton: .left) else { exit(1) }
    event.setIntegerValueField(.mouseEventDeltaX, value: dx)
    event.setIntegerValueField(.mouseEventDeltaY, value: dy)
    event.post(tap: .cghidEventTap)
    usleep(8000)
}

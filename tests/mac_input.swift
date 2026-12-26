// The keyboard, the mouse, the sound devices and the colours of the screen, for tests/mac_standalone_sound.sh.
//   devices                            every output device: name, * the default one, "running" when some program plays through it
//   default <name>                     makes it the system's output
//   key <code> <down|up|tap> [cmd]     click <x> <y> [ctrl]
//   green <x> <y> <w> <h> <file.png>   how many bright green pixels that part of the screen has
//   differ <a.png> <b.png>             how many of 1000 pixels are not the same in the two pictures
import AppKit
import CoreAudio
import ImageIO

// the red, green, blue and alpha of each pixel of a picture
func pixels(_ file: String) -> [UInt8]? {
    guard let source = CGImageSourceCreateWithURL(URL(fileURLWithPath: file) as CFURL, nil),
          let picture = CGImageSourceCreateImageAtIndex(source, 0, nil) else { return nil }
    let w = picture.width, h = picture.height
    var px = [UInt8](repeating: 0, count: w * h * 4)
    let c = CGContext(data: &px, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: CGColorSpaceCreateDeviceRGB(),
                      bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    c.draw(picture, in: CGRect(x: 0, y: 0, width: w, height: h))
    return px
}
func address(_ s: AudioObjectPropertySelector, _ scope: AudioObjectPropertyScope = kAudioObjectPropertyScopeGlobal) -> AudioObjectPropertyAddress {
    return AudioObjectPropertyAddress(mSelector: s, mScope: scope, mElement: 0)
}
func number(_ id: AudioObjectID, _ s: AudioObjectPropertySelector) -> UInt32 {
    var a = address(s), v: UInt32 = 0, size = UInt32(4)
    AudioObjectGetPropertyData(id, &a, 0, nil, &size, &v)
    return v
}
let system = AudioObjectID(kAudioObjectSystemObject)
func outputs() -> [(AudioObjectID, String)] {
    var a = address(kAudioHardwarePropertyDevices), size = UInt32(0)
    guard AudioObjectGetPropertyDataSize(system, &a, 0, nil, &size) == noErr, size > 0 else { return [] }
    var ids = [AudioObjectID](repeating: 0, count: Int(size) / 4)
    AudioObjectGetPropertyData(system, &a, 0, nil, &size, &ids)
    var found: [(AudioObjectID, String)] = []
    for id in ids {
        var streams = address(kAudioDevicePropertyStreams, kAudioObjectPropertyScopeOutput), n = UInt32(0)
        guard AudioObjectGetPropertyDataSize(id, &streams, 0, nil, &n) == noErr, n > 0 else { continue }
        var name = address(kAudioObjectPropertyName), text: Unmanaged<CFString>?, t = UInt32(MemoryLayout<Unmanaged<CFString>?>.size)
        AudioObjectGetPropertyData(id, &name, 0, nil, &t, &text)
        found.append((id, (text?.takeRetainedValue() as String?) ?? "?"))
    }
    return found
}

// Cmd or Ctrl itself, as a person holds it. A program may keep its own account of the keys that are down, and an event that
// only says "with Ctrl" leaves the system believing that the key is still down: every later click is then a right click.
func hold(_ key: CGKeyCode, _ flag: CGEventFlags, _ down: Bool) {
    let e = CGEvent(keyboardEventSource: nil, virtualKey: key, keyDown: down)!
    e.flags = down ? flag : []
    e.post(tap: .cghidEventTap)
    usleep(60000)
}

let args = CommandLine.arguments
switch args.count > 1 ? args[1] : "" {
case "devices":
    let chosen = number(system, kAudioHardwarePropertyDefaultOutputDevice)
    for (id, name) in outputs() {
        print(name + (id == chosen ? " *" : "") + (number(id, kAudioDevicePropertyDeviceIsRunningSomewhere) != 0 ? " running" : ""))
    }
case "default":
    for (id, name) in outputs() where name == args[2] {
        for which in [kAudioHardwarePropertyDefaultOutputDevice, kAudioHardwarePropertyDefaultSystemOutputDevice] {
            var a = address(which), v = id
            AudioObjectSetPropertyData(system, &a, 0, nil, 4, &v)
        }
    }
case "key":
    let cmd = args.count > 4
    if cmd { hold(55, .maskCommand, true) }
    defer { if cmd { hold(55, .maskCommand, false) } }
    for down in args[3] == "tap" ? [true, false] : [args[3] == "down"] {
        let e = CGEvent(keyboardEventSource: nil, virtualKey: CGKeyCode(Int(args[2])!), keyDown: down)!
        if cmd { e.flags = .maskCommand }
        e.post(tap: .cghidEventTap)
        usleep(60000)
    }
case "click":
    let p = CGPoint(x: Double(args[2])!, y: Double(args[3])!)
    let ctrl = args.count > 4
    if ctrl { hold(59, .maskControl, true) }
    defer { if ctrl { hold(59, .maskControl, false) } }
    for t in [CGEventType.mouseMoved, .leftMouseDown, .leftMouseUp] {
        let e = CGEvent(mouseEventSource: nil, mouseType: t, mouseCursorPosition: p, mouseButton: .left)!
        e.flags = ctrl ? .maskControl : []
        e.post(tap: .cghidEventTap)
        usleep(120000)
    }
case "green":
    let shot = Process()
    shot.executableURL = URL(fileURLWithPath: "/usr/sbin/screencapture")
    shot.arguments = ["-x", "-R" + args[2...5].joined(separator: ","), args[6]]
    try shot.run()
    shot.waitUntilExit()
    guard let px = pixels(args[6]) else { print(-1); break }
    print(stride(from: 0, to: px.count, by: 4).filter { px[$0 + 1] > 170 && px[$0] < 150 }.count)
case "differ":
    guard let a = pixels(args[2]), let b = pixels(args[3]), a.count == b.count, !a.isEmpty else { print(-1); break }
    let changed = stride(from: 0, to: a.count, by: 4).filter { i in (0..<3).contains { abs(Int(a[i + $0]) - Int(b[i + $0])) > 30 } }.count
    print(changed * 1000 / (a.count / 4))
default:
    print("what?")
}

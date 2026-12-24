// A virtual MIDI keyboard: 100 s silent, then `seconds - 600` s of chords, runs, levers and program changes on three channels, then silent.
import CoreMIDI
import Foundation
var client = MIDIClientRef(), source = MIDIEndpointRef()
MIDIClientCreate("SSO-25 test" as CFString, nil, nil, &client)
print("source", MIDISourceCreate(client, "SSO-25 test keyboard" as CFString, &source))
let total = Double(CommandLine.arguments[1]) ?? 1500
func send(_ b: [UInt8]) {
    var list = MIDIPacketList(); let p = MIDIPacketListInit(&list)
    _ = MIDIPacketListAdd(&list, 1024, p, 0, b.count, b); MIDIReceived(source, &list)
}
let start = Date(); var held: [(UInt8, UInt8)] = [], n = 0, sent = 0
srand48(5)
while Date().timeIntervalSince(start) < total {
    let t = Date().timeIntervalSince(start)
    if t > 100 && t < total - 600 {
        for (c, k) in held { send([0x80 | c, k, 0]) }; held = []
        for _ in 0..<(3 + Int(drand48() * 6)) { let c = UInt8(drand48() * 2.2), k = UInt8(c == 2 ? 36 + drand48() * 24 : 40 + drand48() * 50); held.append((c, k)); send([0x90 | c, k, 100]); sent += 1 }
        send([0xb0, 11, UInt8(60 + drand48() * 67)]); if n % 40 == 39 { send([0xc0, UInt8(drand48() * 108)]) }; if n % 9 == 0 { send([0xb0, 64, n % 18 == 0 ? 127 : 0]) }
        n += 1; usleep(250_000)
    } else {
        for (c, k) in held { send([0x80 | c, k, 0]) }; held = []; usleep(200_000)
    }
}
print("notes", sent)

// Changes the main screen's mode: 0 = the first one again, n = the n-th of a spread of modes, small and large, 1x and HiDPI. Prints it.
import CoreGraphics
import Foundation
let d = CGMainDisplayID(), n = Int(CommandLine.arguments[1]) ?? 0
let opt = [kCGDisplayShowDuplicateLowResolutionModes: true] as CFDictionary
let all = (CGDisplayCopyAllDisplayModes(d, opt) as? [CGDisplayMode] ?? []).filter { $0.isUsableForDesktopGUI() }.sorted { ($0.width, $0.pixelWidth) < ($1.width, $1.pixelWidth) }
if n == 0 { CGRestorePermanentDisplayConfiguration(); print("restored"); exit(0) }
if all.isEmpty { print("no modes"); exit(0) }
let order = [0, all.count - 1, all.count / 2, all.count / 4, all.count * 3 / 4, 0], m = all[order[(n - 1) % order.count]]
var c: CGDisplayConfigRef?; CGBeginDisplayConfiguration(&c); CGConfigureDisplayWithDisplayMode(c, d, m, nil)
let e = CGCompleteDisplayConfiguration(c, .forSession)   // stays after this program ends
print("\(m.width)x\(m.height) (\(m.pixelWidth) pixels, \(all.count) modes, error \(e.rawValue))")

/* Checks MIDIStreamParser: build and run with `just ios-test`. Exits non-zero on the first failure. */
import Foundation

var failures = 0
func check(_ name: String, _ got: [[UInt8]], _ want: [[UInt8]]) {
    if got == want { print("ok    \(name)") } else {
        failures += 1
        print("FAIL  \(name)\n      got  \(got)\n      want \(want)")
    }
}

@main struct Run {
    static func main() {
        var p = MIDIStreamParser()
        check("note on", p.feed([0x90, 60, 100]), [[0x90, 60, 100]])
        check("two messages in one packet", p.feed([0x90, 62, 1, 0x80, 62, 0]), [[0x90, 62, 1], [0x80, 62, 0]])
        check("running status", p.feed([0x90, 60, 100, 64, 90, 67, 80]), [[0x90, 60, 100], [0x90, 64, 90], [0x90, 67, 80]])
        check("program change (one data byte)", p.feed([0xC0, 5]), [[0xC0, 5]])
        check("message split over two packets", p.feed([0xB0, 74]) + p.feed([127]), [[0xB0, 74, 127]])
        check("sysex in one packet", p.feed([0xF0, 0x7D, 0x02, 0xF7]), [[0xF0, 0x7D, 0x02, 0xF7]])
        let long: [UInt8] = [0xF0, 0x7D, 0x02] + (0..<64).map { UInt8($0) } + [0xF7]
        check("sysex over three packets", p.feed(Array(long[0..<20])) + p.feed(Array(long[20..<50])) + p.feed(Array(long[50...])), [long])
        check("clock inside sysex", p.feed([0xF0, 1, 0xF8, 2, 0xF7]), [[0xF8], [0xF0, 1, 2, 0xF7]])
        check("clock inside a note", p.feed([0x90, 60, 0xF8, 100]), [[0xF8], [0x90, 60, 100]])
        check("running status survives clock", p.feed([0x90, 60, 100, 0xF8, 62, 100]), [[0x90, 60, 100], [0xF8], [0x90, 62, 100]])
        check("status byte ends an open sysex", p.feed([0xF0, 1, 2, 0x90, 60, 100]), [[0x90, 60, 100]])
        var fresh = MIDIStreamParser()
        check("stray data bytes without a status are dropped", fresh.feed([0x10, 0x20]), [])
        check("running status carries on after a message", p.feed([0x10, 0x20]), [[0x90, 0x10, 0x20]])
        check("start, stop", p.feed([0xFA, 0xFC]), [[0xFA], [0xFC]])
        check("song position pointer", p.feed([0xF2, 5, 0]), [[0xF2, 5, 0]])
        check("a new sysex replaces a lost one", p.feed([0xF0, 9, 9, 0xF0, 1, 0xF7]), [[0xF0, 1, 0xF7]])
        print(failures == 0 ? "all good" : "\(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}

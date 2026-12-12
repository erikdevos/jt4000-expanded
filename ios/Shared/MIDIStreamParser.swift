/* Cuts a stream of MIDI bytes into whole messages.
 *
 * CoreMIDI hands over packets: usually one message each, but a system-exclusive message can arrive in
 * several packets and a packet can hold several messages or use running status. The page wants whole
 * messages, as Web MIDI delivers them, so every source has a parser of its own.
 */
struct MIDIStreamParser {
    private var sysex: [UInt8]?
    private var status: UInt8 = 0
    private var data: [UInt8] = []

    /// How many data bytes follow a status byte (nil: none and no message of its own).
    private static func dataLength(_ status: UInt8) -> Int? {
        switch status {
        case 0x80...0xBF, 0xE0...0xEF: return 2
        case 0xC0...0xDF: return 1
        case 0xF1, 0xF3: return 1
        case 0xF2: return 2
        default: return nil
        }
    }

    /// Feeds bytes in; returns the messages that are now complete.
    mutating func feed(_ bytes: [UInt8]) -> [[UInt8]] {
        var out: [[UInt8]] = []
        for b in bytes {
            if b >= 0xF8 {                         // real-time: may fall between the bytes of any message
                out.append([b])
            } else if b == 0xF0 {                  // a new system-exclusive message; one that was open is lost
                sysex = [b]; status = 0; data = []
            } else if b == 0xF7 {
                if var s = sysex { s.append(b); out.append(s) }
                sysex = nil; status = 0; data = []
            } else if b >= 0x80 {                  // another status byte ends an open system-exclusive message
                sysex = nil; status = b; data = []
                if Self.dataLength(b) == nil { out.append([b]); status = 0 }   // tune request and the like
            } else if sysex != nil {
                sysex!.append(b)
            } else if status != 0, let need = Self.dataLength(status) {
                data.append(b)
                if data.count == need {
                    out.append([status] + data)
                    data = []
                    if status >= 0xF0 { status = 0 }          // running status holds for channel messages only
                }
            }
        }
        return out
    }
}

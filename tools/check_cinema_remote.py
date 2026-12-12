"""Check the cinema firmware's editor protocol (CC control and SysEx dump) in the host build.

    uv run --with numpy tools/check_cinema_remote.py

Sends the control changes the browser editor sends, reads the dump the firmware answers with
and compares. Runs in real time for about five seconds.
"""

from __future__ import annotations

import ctypes
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import panel

DUMP_LEN = 69


def main() -> None:
    dll = panel.boot(panel.build("cinema"))
    dll.jt_host_midi_out.argtypes = [ctypes.c_void_p, ctypes.c_int]
    dll.jt_host_midi_out.restype = ctypes.c_int
    buf = (ctypes.c_uint8 * 4096)()
    audio = (ctypes.c_int16 * panel.BLOCK)()

    def run(ms: int) -> None:
        end = time.time() + ms / 1000
        while time.time() < end:
            dll.jt_host_audio(audio, panel.BLOCK)
            time.sleep(0.001)

    def dumps() -> list[bytes]:
        raw = bytes(buf[: dll.jt_host_midi_out(buf, len(buf))])
        out: list[bytes] = []
        cur: list[int] | None = None
        for b in raw:
            if b == 0xF0:
                cur = [b]
            elif cur is not None:
                cur.append(b)
                if b == 0xF7:
                    out.append(bytes(cur))
                    cur = None
        return [m for m in out if m[2] == 0x02]

    def note_ons() -> list[int]:
        """The notes the synth sent out since the last read (outside the SysEx messages)."""
        raw = bytes(buf[: dll.jt_host_midi_out(buf, len(buf))])
        out, i = [], 0
        while i < len(raw):
            if raw[i] == 0xF0:
                while i < len(raw) and raw[i] != 0xF7:
                    i += 1
            elif raw[i] == 0x90 and i + 2 < len(raw):
                out.append(raw[i + 1])
                i += 2
            i += 1
        return out

    def cc(n: int, v: int) -> None:
        dll.jt_host_midi(0xB0, n, v)

    def check(ok: bool, what: str) -> None:
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            sys.exit(1)

    run(600)
    first = dumps()
    check(
        bool(first) and len(first[-1]) == DUMP_LEN,
        f"a dump of {DUMP_LEN} bytes follows power-on",
    )

    for n, v in [
        (20, 1),
        (21, 77),
        (41, 200),
        (29, 99),
        (54, 5),
        (60, 40),
        (70, 18),
        (71, 0),
        (61, 127),
        (62, 1),
        (63, 30),
        (64, 90),
        (65, 200),
        (66, 42),
        (67, 3),
    ]:
        cc(n, v)
    run(400)
    got = dumps()
    check(len(got) == 1, "a burst of control changes makes one dump")
    m = got[-1]
    check(m[4] == 1 and m[5] == 77, "wave and detune are set")
    check(
        m[4 + 21] == 100,
        "a value above the field's range is clamped (CC 41: 200 -> 100)",
    )
    check(m[4 + 9] == 24, "the interval is clamped at 24 (CC 29: 99 -> 24)")
    check(m[44] == 5 and m[50] == 40, "scale and tempo (minus 60) are set")
    check(m[51] == 18 and m[52] == 0 and m[67] == 1, "steps and the run state are set")
    check(
        m[4 + 34 : 4 + 39] == bytes([1, 30, 90, 100, 42]),
        "the five ADSR fields (CC 62 to 66) are set, 200 is clamped to 100",
    )
    check(m[4 + 39] == 3, "the voice limit (CC 67) is set")
    check(all(b < 0x80 for b in m[1:-1]), "the dump is 7-bit clean")

    cc(61, 0)
    dll.jt_host_midi(0xC0, 59, 0)
    run(400)
    check(dumps()[-1][3] == 59, "program change 59 loads preset 60")

    dll.jt_host_midi(0xC0, 96, 0)
    run(400)
    d = dumps()[-1]
    check(d[3] == 96, "program change 96 loads preset 97, the first of bank 7")
    check(
        d[4] == 10 and d[4 + 34 : 4 + 40] == bytes([1, 6, 70, 80, 50, 4]),
        "preset 97 is a supersaw with a custom envelope and four voices",
    )
    dll.jt_host_midi(0xC0, 104, 0)
    run(400)
    d = dumps()[-1]
    check(
        d[3] == 104 and d[4 + 39] == 1,
        "preset 105 is an acid line with one voice (mono)",
    )
    dll.jt_host_midi(0xC0, 111, 0)
    run(400)
    check(dumps()[-1][3] == 111, "program change 111 loads preset 112, the last one")
    dll.jt_host_midi(0xC0, 112, 0)
    run(400)
    check(not dumps(), "program change 112 is out of range and ignored")
    dll.jt_host_midi(0xC0, 59, 0)
    run(400)
    dumps()

    cc(20, 99)
    cc(67, 99)
    run(400)
    d = dumps()[-1]
    check(
        d[4] == 10,
        "a waveform above the last one is clamped (CC 20: 99 -> 10, eleven waveforms)",
    )
    check(d[4 + 39] == 8, "the voice limit is clamped to 8 (CC 67: 99 -> 8)")

    cc(57, 1)
    run(300)
    note_ons()
    dll.jt_host_midi(0x90, 60, 100)
    dll.jt_host_midi(0x90, 64, 100)
    run(1100)
    got = note_ons()
    check(
        len(got) >= 4 and set(got) == {60, 64},
        f"notes from USB MIDI go through the arpeggiator when it is on ({len(got)} notes, {sorted(set(got))})",
    )
    dll.jt_host_midi(0x80, 60, 0)
    dll.jt_host_midi(0x80, 64, 0)
    run(500)
    note_ons()
    run(600)
    check(not note_ons(), "the arpeggio stops when the notes are let go")
    cc(57, 0)
    run(300)
    dumps()

    cc(100, 1)
    run(200)
    check(len(dumps()) == 1, "CC 100 = 1 asks for a dump")
    run(500)
    check(not dumps(), "nothing is sent while nothing changes")
    print("all good")


if __name__ == "__main__":
    main()

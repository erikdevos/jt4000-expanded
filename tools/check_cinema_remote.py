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

DUMP_LEN = 63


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
    check(m[38] == 5 and m[44] == 40, "scale and tempo (minus 60) are set")
    check(m[45] == 18 and m[46] == 0 and m[61] == 1, "steps and the run state are set")
    check(all(b < 0x80 for b in m[1:-1]), "the dump is 7-bit clean")

    cc(61, 0)
    dll.jt_host_midi(0xC0, 59, 0)
    run(400)
    check(dumps()[-1][3] == 59, "program change 59 loads preset 60")

    cc(100, 1)
    run(200)
    check(len(dumps()) == 1, "CC 100 = 1 asks for a dump")
    run(500)
    check(not dumps(), "nothing is sent while nothing changes")
    print("all good")


if __name__ == "__main__":
    main()

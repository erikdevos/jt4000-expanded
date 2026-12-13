"""Check the JT-4000 Expanded firmware's editor protocol (CC control and SysEx dump) in the host build.

    uv run --with numpy tools/check_remote.py

Sends the control changes the browser editor sends, reads the dump the firmware answers with
and compares. Runs in real time for about five seconds.
"""

from __future__ import annotations

import ctypes
import itertools
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import panel

DUMP_LEN = 71


def main() -> None:
    dll = panel.boot(panel.build("expanded"))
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
        (68, 80),
        (69, 200),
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
    check(m[46] == 5 and m[52] == 40, "scale and tempo (minus 60) are set")
    check(m[53] == 18 and m[54] == 0 and m[69] == 1, "steps and the run state are set")
    check(
        m[4 + 34 : 4 + 39] == bytes([1, 30, 90, 100, 42]),
        "the five ADSR fields (CC 62 to 66) are set, 200 is clamped to 100",
    )
    check(m[4 + 39] == 3, "the voice limit (CC 67) is set")
    check(
        m[4 + 40 : 4 + 42] == bytes([80, 100]),
        "the distortion and its tone (CC 68, 69) are set, 200 is clamped to 100",
    )
    check(all(b < 0x80 for b in m[1:-1]), "the dump is 7-bit clean")

    cc(61, 0)
    dll.jt_host_midi(0xC0, 59, 0)
    run(400)
    check(dumps()[-1][3] == 59, "program change 59 loads preset 60")

    # The editor's data.js is generated from the same ORDER[] and tables: every preset the firmware loads must
    # match the editor's copy of it, so that the two cannot drift apart.
    data_js = Path(__file__).resolve().parent.parent / "editor/data.js"
    if data_js.exists():
        text = data_js.read_text()
        presets = json.loads(text[text.index("{") : text.rindex("}") + 1])["presets"]
        wrong = []
        for i, pr in enumerate(presets):
            dll.jt_host_midi(0xC0, i, 0)
            run(120)
            d = dumps()[-1]
            if d[3] != i or list(d[4 : 4 + len(pr["patch"])]) != pr["patch"]:
                wrong.append(pr["name"])
        check(
            not wrong,
            f"all {len(presets)} presets load as the editor's data.js says (wrong: {wrong[:5]})",
        )
    else:
        print(
            "skip  editor/data.js not generated: run `just editor` or `uv run tools/editor_data.py`"
        )

    # The distortion fields are saved in a record of their own (CX01): they must survive a preset change,
    # belong to their preset only, and go away with "forget" (CC 100 = 3).
    def tail(preset: int) -> list[int]:
        dll.jt_host_midi(0xC0, preset, 0)
        run(400)
        d = dumps()[-1]
        return list(d[4 + 40 : 4 + 42])

    tail(5)
    cc(68, 70)
    cc(69, 30)
    cc(100, 2)
    run(900)
    dumps()
    check(tail(6) == [0, 0], "another preset has no distortion")
    check(
        tail(5) == [70, 30],
        "the distortion and its darkness are saved with the preset (CC 100 = 2)",
    )
    cc(100, 3)
    run(900)
    check(
        list(dumps()[-1][4 + 40 : 4 + 42]) == [0, 0],
        "forgetting the tweaks (CC 100 = 3) takes the distortion away",
    )

    dll.jt_host_midi(0xC0, 48, 0)
    run(400)
    d = dumps()[-1]
    check(d[3] == 48, "program change 48 loads preset 49, the first of bank 4 (dance)")
    check(
        d[4] == 10 and d[4 + 34 : 4 + 40] == bytes([1, 6, 70, 80, 50, 4]),
        "preset 49 is a supersaw with a custom envelope and four voices",
    )
    dll.jt_host_midi(0xC0, 56, 0)
    run(400)
    d = dumps()[-1]
    check(
        d[3] == 56 and d[4 + 39] == 1,
        "preset 57 is an acid line with one voice (mono)",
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

    # ---- MIDI clock: what a DAW sends. Time here is counted in blocks, not seconds. ----
    block = panel.BLOCK
    clock = {"at": 0, "next": 0.0, "blocks": 0}

    def play(n: int, bpm: float | None = None) -> list[tuple[int, int]]:
        """Render n blocks with a clock of `bpm` (none: no ticks); (block, note) for each note sent."""
        got: list[tuple[int, int]] = []
        for _ in range(n):
            if bpm:
                every = 32000 * 60 / (bpm * 24)
                while clock["next"] <= clock["at"]:
                    dll.jt_host_midi(0xF8, 0, 0)
                    clock["next"] += every
            else:
                clock["next"] = clock["at"]
            dll.jt_host_audio(audio, block)
            clock["at"] += block
            clock["blocks"] += 1
            got += [(clock["blocks"], x) for x in note_ons()]
        return got

    def gaps(notes: list[tuple[int, int]]) -> list[float]:
        return [(b - a) * block for (a, _), (b, _) in itertools.pairwise(notes)]

    cc(57, 0)
    cc(60, 0)  # the panel's own tempo: 60 BPM, a step every 8000 samples
    for i in range(16):
        cc(70 + i, 14 + i)  # step i plays the note i + 1 above the first
    cc(61, 0)
    play(100)
    note_ons()

    play(3)
    dll.jt_host_midi(0xFA, 0, 0)  # start, before any clock: the first tick takes it
    seq = play(1100, 120)
    steps = gaps(seq)
    check(
        len(seq) >= 15,
        f"a start and a 120 BPM clock play the sequence ({len(seq)} steps in 2.2 s)",
    )
    check(
        abs(sum(steps) / len(steps) - 4000) < block,
        f"the steps follow the clock, not the panel's 60 BPM (average {sum(steps) / len(steps):.0f} samples, 4000 expected)",
    )
    # The notes are sent out by the main loop, a few blocks after the audio plays them, so this
    # spread is wider than the sound's own (the audio steps land within half a block of the ticks).
    check(
        max(steps) - min(steps) <= 10 * block,
        f"the steps are even (spread {max(steps) - min(steps):.0f} samples)",
    )
    pitches = [n for _, n in seq]
    check(
        all((b - a) % 16 == 1 or b - a == -15 for a, b in itertools.pairwise(pitches)),
        "the clock starts at step 1 and plays the steps in order",
    )

    seq = play(1500, 90)
    steps = gaps(seq[-12:])
    check(
        abs(sum(steps) / len(steps) - 5333.3) < block,
        f"a slower clock slows the steps (average {sum(steps) / len(steps):.0f} samples at 90 BPM, 5333 expected)",
    )

    dll.jt_host_midi(0xFC, 0, 0)
    play(8, 90)
    note_ons()
    check(not play(500, 90), "stop (FC) ends the sequence while the clock keeps coming")
    last = pitches[-1]
    dll.jt_host_midi(0xF2, 5, 0)  # song position: sixteenth 5
    dll.jt_host_midi(0xFB, 0, 0)  # continue
    seq = play(500, 120)
    check(
        len(seq) >= 2
        and (seq[0][1] - last) % 16
        in (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15),
        "continue (FB) after a song position (F2) plays again",
    )
    base = pitches[0]
    check(
        seq[0][1] == base + 5,
        f"the first step after position 5 is step 6 (note {seq[0][1]}, {base + 5} expected)",
    )

    seq = play(600)  # the clock stops
    check(len(seq) <= 1, "half a second without a tick stops the sequencer")
    cc(61, 127)
    seq = play(1200)
    steps = gaps(seq)
    check(
        len(seq) >= 5 and abs(sum(steps) / len(steps) - 8000) < 2 * block,
        f"the panel's own tempo comes back after the clock ({len(seq)} steps, average {sum(steps) / max(len(steps), 1):.0f} samples, 8000 expected)",
    )
    cc(61, 0)
    play(100)
    note_ons()

    dll.jt_host_midi(
        0xFA, 0, 0
    )  # a start and no clock: the sequencer plays at the panel's tempo
    seq = play(1200)
    dll.jt_host_midi(0xFC, 0, 0)
    play(50)
    note_ons()
    check(
        len(seq) >= 3,
        f"a start with no clock plays at the panel's tempo ({len(seq)} steps in 2.4 s)",
    )
    check(not play(400), "stop (FC) ends it")

    cc(57, 1)  # the arpeggiator on the clock: the notes land on the steps
    play(20)
    note_ons()
    dll.jt_host_midi(0x90, 60, 100)
    play(10, 120)
    got = play(1100, 120)
    st = gaps(got)
    check(
        len(got) >= 14 and abs(sum(st) / len(st) - 4000) < block,
        f"the arpeggio at 1/16 plays one note a step ({len(got)} notes, average {sum(st) / len(st):.0f} samples, 4000 expected)",
    )
    cc(58, 0)  # 1/8: every second step
    play(30, 120)
    note_ons()
    got = play(1600, 120)
    st = gaps(got)
    check(
        len(got) >= 8 and abs(sum(st) / len(st) - 8000) < block,
        f"the arpeggio at 1/8 plays every second step (average {sum(st) / len(st):.0f} samples, 8000 expected)",
    )
    for rate, every, name in [(2, 2000, "1/32"), (3, 8000 / 3, "the 1/16 triplet")]:
        cc(58, rate)
        play(30, 120)
        note_ons()
        got = play(1000, 120)
        st = gaps(got)
        check(
            len(got) >= 12 and abs(sum(st) / len(st) - every) < block,
            f"the arpeggio at {name} plays on the ticks (average {sum(st) / len(st):.0f} samples, {every:.0f} expected)",
        )
    dll.jt_host_midi(0x80, 60, 0)
    play(100)
    cc(58, 1)
    cc(57, 0)
    play(100)
    dumps()

    cc(100, 1)
    run(200)
    check(len(dumps()) == 1, "CC 100 = 1 asks for a dump")
    run(500)
    check(not dumps(), "nothing is sent while nothing changes")
    print("all good")


if __name__ == "__main__":
    main()

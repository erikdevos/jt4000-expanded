"""Check that the browser simulator sounds like the host build.

    uv run --with numpy tools/check_cinema_wasm.py

Builds `cinema` for WebAssembly (needs Emscripten) and for this computer, plays the same notes
on a few presets through both, and compares the samples. The two run the same firmware source,
so they agree to a couple of steps of a 16-bit sample; a bigger difference means the browser
build has drifted from the host build. Needs `node` (version 18 or later) next to `emcc`.
"""

from __future__ import annotations

import ctypes
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
import panel

# warm pad, a bell-like patch, oblivion, a retro one, a supersaw (mono voice limit and custom ADSR) and an acid line
PRESETS = (0, 30, 59, 70, 96, 104)

JS = """
const fs = require("fs");
const { JTSim } = require(process.argv[2]);
const sim = new JTSim(new WebAssembly.Module(fs.readFileSync(process.argv[3])));
const preset = +process.argv[4], chunks = [];
const run = n => { while (n > 0) { const k = Math.min(n, 1024); chunks.push(Int16Array.from(sim.render(k))); n -= k; } };
run(19200); sim.midi([0xC0, preset]); run(9600); sim.midi([0x90, 60, 100]); run(32000); sim.midi([0x80, 60, 0]); run(24000);
const all = new Int16Array(chunks.reduce((a, c) => a + c.length, 0)); let o = 0;
for (const c of chunks) { all.set(c, o); o += c.length; }
fs.writeFileSync(process.argv[5], Buffer.from(all.buffer));
"""


def native(preset: int, out_file: str) -> None:
    """Play the script through the host build and write the samples; one process per preset, the library keeps its state."""
    dll = panel.boot(panel.build("cinema"))
    out: list[np.ndarray] = []

    def run(n: int) -> None:
        while n > 0:
            k = min(n, 1024)
            buf = (ctypes.c_int16 * k)()
            dll.jt_host_audio(buf, k)
            out.append(np.frombuffer(buf, dtype=np.int16).copy())
            n -= k

    run(19200)
    dll.jt_host_midi(0xC0, preset, 0)
    run(9600)
    dll.jt_host_midi(0x90, 60, 100)
    run(32000)
    dll.jt_host_midi(0x80, 60, 0)
    run(24000)
    np.concatenate(out).tofile(out_file)


def main() -> None:
    if len(sys.argv) == 4 and sys.argv[1] == "--native":
        native(int(sys.argv[2]), sys.argv[3])
        return
    subprocess.run(
        ["make", "-C", str(ROOT / "sdk"), "APP=cinema", "wasm"],
        check=True,
        capture_output=True,
    )
    wasm = ROOT / "sdk/build/wasm/cinema.wasm"
    worklet = ROOT / "tools/editor/sim-worklet.js"
    with tempfile.TemporaryDirectory() as tmp:
        js = Path(tmp) / "render.js"
        js.write_text(JS)
        for preset in PRESETS:
            raw = Path(tmp) / f"p{preset}.raw"
            subprocess.run(
                ["node", str(js), str(worklet), str(wasm), str(preset), str(raw)],
                check=True,
            )
            web = np.fromfile(raw, dtype=np.int16).astype(float)
            hostraw = Path(tmp) / f"h{preset}.raw"
            subprocess.run(
                [sys.executable, __file__, "--native", str(preset), str(hostraw)],
                check=True,
            )
            host = np.fromfile(hostraw, dtype=np.int16).astype(float)
            n = min(len(web), len(host))
            diff = float(np.abs(web[:n] - host[:n]).max())
            ok = n > 80000 and web.std() > 100 and diff <= 4
            print(
                f"{'ok   ' if ok else 'FAIL '} preset {preset + 1:2d}: {n} samples, rms {web.std():.0f}, largest difference {diff:.0f}"
            )
            if not ok:
                sys.exit(1)


if __name__ == "__main__":
    main()

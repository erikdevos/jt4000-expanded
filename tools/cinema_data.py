"""Read the cinema firmware's source and write the data the browser editor draws from.

    uv run tools/cinema_data.py            # writes tools/editor/data.js

The presets, effect fields, envelopes, scales, chords and names come straight from
sdk/examples/cinema/main.c, so the editor shows what the firmware has and cannot drift from it.
"""

from __future__ import annotations

import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "sdk/examples/cinema/main.c"
OUT = ROOT / "tools/editor/data.js"


def fail(msg: str) -> None:
    sys.exit(f"error: {msg}")


def block(src: str, start: str, end: str = "};") -> str:
    """The text from `start` to the first `end` after it."""
    i = src.find(start)
    if i < 0:
        fail(f"cinema/main.c has no '{start}'")
    j = src.find(end, i)
    return src[i:j]


def fields(src: str, macro: str) -> list[str]:
    """Field names of CORE_FIELDS or FX_FIELDS, in struct order."""
    m = re.search(rf"#define {macro}\s*\\\n(.*?)\n\n", src, re.DOTALL)
    if not m:
        fail(f"cinema/main.c has no #define {macro}")
    text = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.DOTALL).replace("\\", " ")
    names: list[str] = []
    for decl in re.findall(r"uint8_t\s+([^;]+);", text):
        names += [n.strip() for n in decl.split(",") if n.strip()]
    return names


def strings(src: str, name: str) -> list[str]:
    body = block(src, f"{name}[", "};")
    return re.findall(r'"([^"]*)"', body)


def numbers(text: str) -> list[int]:
    return [int(x) for x in re.findall(r"-?\d+", text)]


def main() -> None:
    src = SOURCE.read_text()
    core = fields(src, "CORE_FIELDS")
    fx = fields(src, "FX_FIELDS")
    names = core + fx
    if len(names) != 34:
        fail(
            f"expected 34 patch fields, found {len(names)}: the firmware and editor protocol must change together"
        )

    waves = re.findall(r"WAVE_(\w+)", block(src, "enum { WAVE_SAW", ";"))[:3]
    env_names = re.findall(r"ENV_(\w+)", block(src, "enum { ENV_PAD", ";"))

    def enum_value(token: str) -> int:
        if token.startswith("WAVE_"):
            return waves.index(token[5:])
        return env_names.index(token[4:])

    # Factory presets: {"NAME", {WAVE_X, ..., dfeed}, bright},
    table = block(src, "static const preset_t PRESET[FACTORY]", "\n};")
    rows = re.findall(r'\{"([^"]+)",\s*\{([^}]*)\},\s*(-?\d+)\}', table)
    # Effect fields by preset number minus one: [3] = {.wobble = 60, ...},
    fxs: dict[int, dict[str, int]] = {}
    for idx, body in re.findall(
        r"\[(\d+)\]\s*=\s*\{([^}]*)\}",
        block(src, "static const fx_t PRESET_FX", "\n};"),
    ):
        fxs[int(idx)] = {k: int(v) for k, v in re.findall(r"\.(\w+)\s*=\s*(\d+)", body)}

    init_row = re.search(r"INIT_CORE\s*=\s*\{([^}]*)\}", src)
    if not init_row:
        fail("cinema/main.c has no INIT_CORE")

    def core_values(text: str) -> list[int]:
        out = []
        for tok in (t.strip() for t in text.split(",")):
            out.append(enum_value(tok) if re.match(r"(WAVE|ENV)_", tok) else int(tok))
        if len(out) != len(core):
            fail(f"a preset row has {len(out)} core values, the struct has {len(core)}")
        return out

    # Family ranges from family(): preset < 6 ? "PAD" : preset < 11 ? "STR" ...
    fam_src = block(src, "static const char *family(int preset)", "}")
    fam = re.findall(r'preset < (\d+) \? "(\w+)\s*"', fam_src) + [("96", "USR")]

    def family(i: int) -> str:
        for limit, name in fam:
            if i < int(limit):
                return name
        return "USR"

    presets = []
    for i, (name, body, bright) in enumerate(rows):
        patch = core_values(body) + [fxs.get(i, {}).get(f, 0) for f in fx]
        presets.append(
            {
                "n": i + 1,
                "name": name,
                "family": family(i),
                "bank": i // 16 + 1,
                "bright": int(bright),
                "patch": patch,
            }
        )
    if len(presets) != 80:
        fail(f"expected 80 factory presets, parsed {len(presets)}")
    init_patch = core_values(init_row.group(1)) + [0] * len(fx)
    for i in range(80, 96):
        presets.append(
            {
                "n": i + 1,
                "name": f"USER {i - 79:02d}",
                "family": "USR",
                "bank": 6,
                "bright": 0,
                "patch": init_patch,
            }
        )

    envs = []
    env_src = block(src, "} ENV[ENVS]", "};")
    for name, a, d, s, r in re.findall(
        r'\{"(\w+)",\s*([\d.]+)f,\s*([\d.]+)f,\s*([\d.]+)f,\s*([\d.]+)f\}', env_src
    ):
        envs.append(
            {
                "name": name,
                "attack": float(a),
                "decay": float(d),
                "sustain": float(s),
                "release": float(r),
            }
        )
    if len(envs) != len(env_names):
        fail(f"parsed {len(envs)} envelopes, the enum has {len(env_names)}")

    scales = [
        {"name": n, "steps": s}
        for n, s in zip(
            strings(src, "SCALE_NAME"),
            [
                numbers(m)
                for m in re.findall(
                    r"\{\d+,\s*\{([^}]*)\}\}", block(src, "SCALE[9]", "};")
                )
            ],
        )
    ]
    chords = [
        numbers(m)
        for m in re.findall(r"\{\d+,\s*\{([^}]*)\}\}", block(src, "CHORD[10]", "};"))
    ]

    # Recent commits (hash, date, subject; no author data) and the files with uncommitted changes.
    def git(*args: str) -> list[str]:
        r = subprocess.run(
            ["git", "-C", str(ROOT), *args], capture_output=True, text=True, check=False
        )
        return r.stdout.splitlines() if r.returncode == 0 else []

    history = []
    for line in git("log", "-n", "40", "--format=%h|%ad|%s", "--date=short"):
        h, d, subject = line.split("|", 2)
        history.append({"hash": h, "date": d, "subject": subject})
    uncommitted = [ln[3:] for ln in git("status", "--short")]

    data = {
        "history": history,
        "uncommitted": uncommitted,
        "fields": names,
        "coreCount": len(core),
        "waves": waves,
        "envNames": env_names,
        "presets": presets,
        "envs": envs,
        "scales": scales,
        "chords": chords,
        "chordNames": strings(src, "CHORD_NAME"),
        "rootNames": strings(src, "ROOT_NAME"),
        "arpNames": strings(src, "ARP_NAME"),
        "rateNames": strings(src, "RATE_NAME"),
        "octNames": strings(src, "OCT_NAME"),
    }
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(
        "// Generated by tools/cinema_data.py from sdk/examples/cinema/main.c. Do not edit.\n"
        f"window.CINEMA = {json.dumps(data, separators=(',', ':'))};\n"
    )
    print(
        f"wrote {OUT.relative_to(ROOT)}: {len(presets)} presets, {len(names)} fields, {len(envs)} envelopes"
    )


if __name__ == "__main__":
    main()

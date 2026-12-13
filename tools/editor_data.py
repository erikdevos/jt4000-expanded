"""Read the JT-4000 Expanded firmware's source and write the data the browser editor draws from.

    uv run tools/editor_data.py            # writes editor/data.js
    uv run tools/editor_data.py --release  # the same without the list of uncommitted files, for a public site

The presets, effect fields, envelopes, scales, chords and names come straight from
firmware/main.c, so the editor shows what the firmware has and cannot drift from it.
"""

from __future__ import annotations

import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "firmware/main.c"
OUT = ROOT / "editor/data.js"


def fail(msg: str) -> None:
    sys.exit(f"error: {msg}")


def block(src: str, start: str, end: str = "};") -> str:
    """The text from `start` to the first `end` after it."""
    i = src.find(start)
    if i < 0:
        fail(f"firmware/main.c has no '{start}'")
    j = src.find(end, i)
    return src[i:j]


def fields(src: str, macro: str) -> list[str]:
    """Field names of CORE_FIELDS or FX_FIELDS, in struct order."""
    m = re.search(rf"#define {macro}\s*\\\n(.*?)\n\n", src, re.DOTALL)
    if not m:
        fail(f"firmware/main.c has no #define {macro}")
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
    envf = fields(src, "ENV_FIELDS")
    poly = fields(src, "POLY_FIELDS")
    dist = fields(src, "DIST_FIELDS")
    names = core + fx + envf + poly + dist
    if len(names) != 42:
        fail(
            f"expected 42 patch fields, found {len(names)}: the firmware and editor protocol must change together"
        )

    waves = re.findall(r"WAVE_(\w+)", block(src, "enum { WAVE_SAW", ";"))
    env_names = re.findall(r"ENV_(\w+)", block(src, "enum { ENV_PAD", ";"))

    def enum_value(token: str) -> int:
        if token.startswith("WAVE_"):
            return waves.index(token[5:])
        return env_names.index(token[4:])

    # Factory presets: {"NAME", {WAVE_X, ..., dfeed}, bright},
    table = block(src, "static const preset_t PRESET[FACTORY]", "\n};")
    rows = re.findall(r'\{"([^"]+)",\s*\{([^}]*)\},\s*(-?\d+)\}', table)

    # Effect fields and the extras (custom ADSR, voice limit) by place in the table:
    # [3] = {.wobble = 60, ...},
    def designated(start: str) -> dict[int, dict[str, int]]:
        out: dict[int, dict[str, int]] = {}
        for idx, body in re.findall(
            r"\[(\d+)\]\s*=\s*\{([^}]*)\}", block(src, start, "\n};")
        ):
            out[int(idx)] = {
                k: int(v) for k, v in re.findall(r"\.(\w+)\s*=\s*(\d+)", body)
            }
        return out

    fxs = designated("static const fx_t PRESET_FX")
    exs = designated("static const ex_t PRESET_EX")

    init_row = re.search(r"INIT_CORE\s*=\s*\{([^}]*)\}", src)
    if not init_row:
        fail("firmware/main.c has no INIT_CORE")

    def core_values(text: str) -> list[int]:
        out = []
        for tok in (t.strip() for t in text.split(",")):
            out.append(enum_value(tok) if re.match(r"(WAVE|ENV)_", tok) else int(tok))
        if len(out) != len(core):
            fail(f"a preset row has {len(out)} core values, the struct has {len(core)}")
        return out

    # Family ranges from family(): preset < 6 ? "PAD" : preset < 11 ? "STR" ...
    fam_src = block(src, "static const char *family(int preset)", "}")
    fam = re.findall(r'preset < (\d+) \? "(\w+)\s*"', fam_src)
    last_fam = re.search(r': "(\w+)\s*";', fam_src)
    if not last_fam:
        fail("firmware/main.c: family() has no final family")

    def family(n: int) -> str:
        """The family of a preset by its number (0-based)."""
        for limit, name in fam:
            if n < int(limit):
                return name
        return last_fam.group(1)

    # ORDER[] in main.c puts the presets in themes: entry n is the slot of preset n (0-based). A slot is the place of the
    # sound in PRESET[] (the table index, +16 from slot 96 on because the 16 USER slots 80 to 95 are not in the table).
    order_src = re.sub(
        r"/\*.*?\*/",
        "",
        block(src, "static const uint8_t ORDER[PRESETS]", "\n};"),
        flags=re.DOTALL,
    )
    order = [int(v) for v in re.findall(r"(\d+),", order_src)]
    if sorted(order) != list(range(112)):
        fail("firmware/main.c: ORDER[] is not a permutation of 0 to 111")

    def slot_table_index(slot: int) -> int:
        return slot if slot < 80 else slot - 16

    init_patch = core_values(init_row.group(1)) + [0] * (
        len(fx) + len(envf) + len(poly) + len(dist)
    )
    if len(rows) != 96:
        fail(f"expected 96 factory presets, parsed {len(rows)}")
    presets = []
    for n0, slot in enumerate(order):
        if 80 <= slot <= 95:
            name, patch, bright = f"USER {slot - 79:02d}", init_patch, 0
        else:
            i = slot_table_index(slot)
            name, body, bright = rows[i]
            patch = (
                core_values(body)
                + [fxs.get(i, {}).get(f, 0) for f in fx]
                + [exs.get(i, {}).get(f, 0) for f in envf + poly + dist]
            )
        presets.append(
            {
                "n": n0 + 1,
                "name": name,
                "family": family(n0),
                "bank": n0 // 16 + 1,
                "bright": int(bright),
                "patch": patch,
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
    # A site for the public leaves out the working tree's file names: --release.
    uncommitted = (
        [] if "--release" in sys.argv else [ln[3:] for ln in git("status", "--short")]
    )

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
        "// Generated by tools/editor_data.py from firmware/main.c. Do not edit.\n"
        f"window.EXPANDED = {json.dumps(data, separators=(',', ':'))};\n"
    )
    print(
        f"wrote {OUT.relative_to(ROOT)}: {len(presets)} presets, {len(names)} fields, {len(envs)} envelopes"
    )


if __name__ == "__main__":
    main()

# JT-4000 custom firmware SDK. Apps are the folders in sdk/examples.
# Needs: arm-none-eabi-gcc, uv; ffmpeg for videos; the `speak` command to change word banks.

uv := "uv"
panel := "uv run --with pygame-ce --with sounddevice --with numpy tools/panel.py"
stock_image := "firmware/JT-4000_INTFLASH_CRY_V115.bin"

# List recipes
default:
    @just --list

# === Firmware ===

# List apps
[group('firmware')]
apps:
    @ls sdk/examples

# Build an app
[group('firmware')]
build app="hello":
    make -C sdk APP={{ app }}

# Build and flash an app
[group('firmware')]
flash app:
    make -C sdk APP={{ app }} flash

# New app from hello
[group('firmware')]
new app:
    make -C sdk APP={{ app }} new

# Flash stock firmware
[group('firmware')]
stock:
    test -f {{ stock_image }} || {{ uv }} run tools/fwfetch.py
    {{ uv }} run tools/flash.py flash {{ stock_image }}

# Download stock firmware
[group('firmware')]
fetch *args:
    {{ uv }} run tools/fwfetch.py {{ args }}

# Remove build output
[group('firmware')]
clean:
    make -C sdk clean

# === Preview ===

# Run an app in the synth window
[group('preview')]
host app *args:
    {{ panel }} {{ app }} {{ args }}

# Browser editor for cinema: patch editor, step editor, remote control over USB (Chrome or Edge) and a simulator of the synth (needs emcc)
[group('preview')]
editor port="8765":
    {{ uv }} run tools/cinema_data.py
    @if command -v emcc >/dev/null; then make -C sdk APP=cinema wasm && cp sdk/build/wasm/cinema.wasm tools/editor/cinema.wasm; else echo "emcc not found: the simulator in the editor is off (brew install emscripten)"; fi
    (open -a "Google Chrome" http://localhost:{{ port }} || open http://localhost:{{ port }}) >/dev/null 2>&1 &
    python3 -m http.server {{ port }} --bind 127.0.0.1 --directory tools/editor

# Check that the editor's browser simulator sounds like the host build (needs emcc and node)
[group('qa')]
check-wasm:
    {{ uv }} run --with numpy tools/check_cinema_wasm.py

# Check cinema's editor protocol in the host build
[group('qa')]
check-remote:
    {{ uv }} run --with numpy tools/check_cinema_remote.py

# Screenshot an app
[group('preview')]
shot app ms="3000" *args:
    {{ panel }} {{ app }} --ms {{ ms }} {{ args }}

# Record a video of an app
[group('preview')]
video app ms="8000" out="demo.mp4" *args:
    {{ panel }} {{ app }} --ms {{ ms }} --video {{ out }} {{ args }}

# Run the ARM binary in the simulator
[group('preview')]
sim app="hello" *args:
    make -C sdk APP={{ app }}
    {{ uv }} run --with unicorn tools/emu.py sdk/build/{{ app }}/{{ app }}.bin {{ args }}

# === Words ===

# Rebuild an app's word bank
[group('words')]
words app *args:
    {{ uv }} run --with numpy tools/lpcwords.py --list sdk/examples/{{ app }}/words.txt --out sdk/examples/{{ app }}/words.h {{ args }}

# MIDI files to trance riffs
[group('words')]
riffs *args:
    {{ uv }} run --with mido tools/riff.py {{ args }}

# === QA ===

# Build every app, both targets
[group('qa')]
build-all:
    for app in $(ls sdk/examples); do make -s -C sdk APP=$app && make -s -C sdk APP=$app host || exit 1; done

# Lint, no changes
[group('qa')]
lint:
    {{ uv }} run ruff check .
    {{ uv }} run ruff format --check .

# Format Python
[group('qa')]
format:
    {{ uv }} run ruff format .
    {{ uv }} run ruff check --fix .

# Lint and build all
[group('qa')]
check: lint build-all

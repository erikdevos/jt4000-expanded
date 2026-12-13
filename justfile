# JT-4000 Micro Expanded: the firmware, its browser editor and the tools around them.
# Needs: arm-none-eabi-gcc, uv; emcc (Emscripten) for the editor's simulator; ffmpeg for videos.

uv := "uv"
panel := "uv run --with pygame-ce --with sounddevice --with numpy tools/panel.py"
stock_image := "stock/JT-4000_INTFLASH_CRY_V115.bin"

# List recipes
default:
    @just --list

# === Firmware ===

# Build the firmware (or one of core/examples)
[group('firmware')]
build app="expanded":
    make APP={{ app }}

# Build and flash the firmware to the synth
[group('firmware')]
flash app="expanded":
    make APP={{ app }} flash

# Flash the JT-4000 Micro's stock firmware
[group('firmware')]
stock:
    test -f {{ stock_image }} || {{ uv }} run tools/fwfetch.py
    {{ uv }} run tools/flash.py flash {{ stock_image }}

# Flash the JT-4000M's stock firmware (downloads it first if needed)
[group('firmware')]
stock-m:
    {{ uv }} run tools/fwfetch.py --m
    {{ uv }} run tools/flash.py flash "$(ls -t stock/JT-4000M_*.bin | head -1)"

# Download stock firmware
[group('firmware')]
fetch *args:
    {{ uv }} run tools/fwfetch.py {{ args }}

# Remove build output
[group('firmware')]
clean:
    make clean

# === Editor and preview ===

# Browser editor: patches, step sequencer, remote control over USB (Chrome or Edge) and a simulator of the synth (needs emcc)
[group('preview')]
editor port="8765":
    {{ uv }} run --no-project tools/editor_data.py
    @if command -v emcc >/dev/null; then make wasm && cp build/wasm/expanded.wasm editor/expanded.wasm; else echo "emcc not found: the simulator in the editor is off (brew install emscripten)"; fi
    (open -a "Google Chrome" http://localhost:{{ port }} || open http://localhost:{{ port }}) >/dev/null 2>&1 &
    python3 -m http.server {{ port }} --bind 127.0.0.1 --directory editor

# The editor on your local network, so that a phone on the same wifi can open it (plain http: no simulator sound, MIDI only)
[group('preview')]
editor-lan port="8766":
    {{ uv }} run --no-project tools/editor_data.py --release
    @ip=$(ipconfig getifaddr en0 2>/dev/null || ipconfig getifaddr en1 2>/dev/null); echo "Open on the phone: http://$ip:{{ port }}   (Ctrl-C stops it; everyone on this network can open the page meanwhile)"
    python3 -m http.server {{ port }} --bind 0.0.0.0 --directory editor

# Check the MIDI byte parser of the iPhone app (needs only the Swift tools of this Mac)
[group('preview')]
ios-test:
    mkdir -p build/ios-test
    swiftc -parse-as-library -o build/ios-test/parser_test ios/Shared/MIDIStreamParser.swift ios/Tests/parser_test.swift
    build/ios-test/parser_test

# Try the iPhone app's Web MIDI bridge on this Mac, with the real synth (add `--selftest` for a check without a window, `--click-sim` to try the simulator, `--shots DIR --size WxH --insets t,b,l,r` for pictures of the screens at a phone's size)
[group('preview')]
ios-harness *args:
    mkdir -p build/ios-test
    swiftc -o build/ios-test/harness ios/Shared/MIDIStreamParser.swift ios/Shared/WebMIDIBridge.swift ios/Shared/LocalServer.swift ios/MacHarness/main.swift -framework Cocoa -framework WebKit -framework CoreMIDI -framework Network
    build/ios-test/harness {{ args }}

# Build the iPhone app as an unsigned .ipa in build/ios (needs Xcode; or run the "iOS app" workflow on GitHub)
[group('preview')]
ios-ipa: site
    ios/build.sh

# The editor as a static site in build/site, for any web host (https is needed on a phone; needs emcc)
[group('preview')]
site:
    @command -v emcc >/dev/null || { echo "error: emcc not found: the site would have no simulator (brew install emscripten)"; exit 1; }
    {{ uv }} run --no-project tools/editor_data.py --release
    make wasm && cp build/wasm/expanded.wasm editor/expanded.wasm
    rm -rf build/site && mkdir -p build/site
    cp -R editor/. build/site/ && rm -f build/site/.gitignore
    {{ uv }} run --no-project tools/editor_data.py
    @echo "built build/site: $(du -sh build/site | cut -f1)"

# Run the firmware in a window that looks like the synth, with sound
[group('preview')]
host app="expanded" *args:
    {{ panel }} {{ app }} {{ args }}

# Screenshot of the firmware in the window
[group('preview')]
shot app="expanded" ms="3000" *args:
    {{ panel }} {{ app }} --ms {{ ms }} {{ args }}

# Record a video of the firmware in the window
[group('preview')]
video app="expanded" ms="8000" out="demo.mp4" *args:
    {{ panel }} {{ app }} --ms {{ ms }} --video {{ out }} {{ args }}

# Run the ARM binary in the simulator
[group('preview')]
sim app="expanded" *args:
    make APP={{ app }}
    {{ uv }} run --with unicorn tools/emu.py build/{{ app }}/{{ app }}.bin {{ args }}

# === QA ===

# Check that the editor's browser simulator sounds like the host build (needs emcc and node)
[group('qa')]
check-wasm:
    {{ uv }} run --with numpy tools/check_wasm.py

# Check the editor protocol, the arpeggiator and the MIDI clock in the host build
[group('qa')]
check-remote:
    {{ uv }} run --with numpy tools/check_remote.py

# Build the firmware and the examples, for the synth and for this computer
[group('qa')]
build-all:
    for app in expanded hello bringup; do make -s APP=$app && make -s APP=$app host || exit 1; done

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

# JT-4000 Micro Expanded firmware. Usage:
#   make                 build the firmware (firmware/)
#   make APP=hello       build one of the small examples in core/examples
#   make flash           build, package and flash (synth on USB; or hold OSC+SETTINGS at power-on)
#   make sim             run the build in the simulator and draw the display
#   make host            build it for this computer, for tools/panel.py (a window that looks like the synth)
#   make wasm            build it for the browser, for the editor's simulator (needs Emscripten)
APP    ?= expanded
DEFS   ?=
# The firmware is firmware/; every other APP is a folder in core/examples.
APPDIR := $(if $(wildcard core/examples/$(APP)),core/examples/$(APP),firmware)
TAG    := $(APP)$(subst =,,$(subst -D,_,$(strip $(DEFS))))
BUILD  := build/$(TAG)
CC     := arm-none-eabi-gcc
CFLAGS := -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16 -O2 -g -ffreestanding -ffunction-sections -fdata-sections \
          -Wall -Wextra -Wno-override-init -Icore/include $(DEFS)
LDFLAGS := -nostdlib -Wl,--gc-sections -Wl,-T,core/ld/jt4000.ld -Wl,-Map,$(BUILD)/$(APP).map
SRC    := $(wildcard core/src/*.c) $(wildcard $(APPDIR)/*.c)

all: $(BUILD)/$(APP).cry.bin

$(BUILD)/$(APP).elf: $(SRC) core/include/*.h $(wildcard $(APPDIR)/*.h) core/ld/jt4000.ld
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SRC) $(LDFLAGS) -lgcc -o $@
	arm-none-eabi-size $@

$(BUILD)/$(APP).bin: $(BUILD)/$(APP).elf
	arm-none-eabi-objcopy -O binary $< $@

# Pad, write the trailer the bootloader checks, and encrypt.
$(BUILD)/$(APP).cry.bin: $(BUILD)/$(APP).bin
	uv run tools/fwpack.py build $< $@

flash: $(BUILD)/$(APP).cry.bin
	uv run tools/flash.py flash $<

sim: $(BUILD)/$(APP).bin
	uv run --with unicorn tools/emu.py $<

# The same source, built for this computer: a shared library that tools/panel.py draws
# and plays. core/host/host.c stands in for the hardware drivers.
HOSTSRC := core/src/dsp.c core/src/oled.c core/src/store.c core/host/host.c
HOSTLIB := build/host/$(APP).$(if $(filter Darwin,$(shell uname)),dylib,so)
host: $(HOSTLIB)
$(HOSTLIB): $(HOSTSRC) $(wildcard $(APPDIR)/*.c) core/include/*.h $(wildcard $(APPDIR)/*.h)
	@mkdir -p build/host
	cc -O2 -g -shared -fPIC -DJT_HOST -Dmain=jt_firmware_main -Wall -Wextra -Wno-override-init -Wno-initializer-overrides \
	   -Icore/include $(HOSTSRC) $(wildcard $(APPDIR)/*.c) -lpthread -o $@

# The same source once more, for a browser tab: WebAssembly that editor/sim-worklet.js runs
# in an AudioWorklet. Needs Emscripten (brew install emscripten). The firmware's main() parks and
# resumes with Asyncify, see core/host/host.c.
WASM := build/wasm/$(APP).wasm
wasm: $(WASM)
$(WASM): $(HOSTSRC) $(wildcard $(APPDIR)/*.c) core/include/*.h $(wildcard $(APPDIR)/*.h)
	@mkdir -p build/wasm
	emcc -O2 -DJT_HOST -Dmain=jt_firmware_main -Wall -Wextra -Wno-override-init -Wno-initializer-overrides \
	   -Icore/include $(HOSTSRC) $(wildcard $(APPDIR)/*.c) \
	   --no-entry -sSTANDALONE_WASM -sASYNCIFY -sASYNCIFY_IMPORTS=jt_wasm_yield -sERROR_ON_UNDEFINED_SYMBOLS=0 \
	   -sINITIAL_MEMORY=4MB -sALLOW_MEMORY_GROWTH=0 -sSTACK_SIZE=256KB \
	   -sEXPORTED_FUNCTIONS=_jt_wasm_firmware,_jt_wasm_stack_top,_jt_wasm_io,_jt_wasm_pcm,_jt_wasm_park,_jt_host_audio,_jt_host_midi,_jt_host_midi_out,_jt_host_input,_jt_host_display,_jt_host_leds,_jt_host_start,_emscripten_stack_get_current,__emscripten_stack_restore \
	   -o $@

clean:
	rm -rf build

.PHONY: all flash sim clean host wasm

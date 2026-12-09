# RETRO DIAMOND 9 - Makefile
#
#   make            -> release build for the calculator: dist/RetroDiamond9.tns
#   make release    -> same as make
#   make debug      -> calculator build with -O0 -g and asserts: dist/RetroDiamond9-debug.tns
#   make test       -> builds and runs the host unit/integration tests
#   make test-arm   -> same tests built for the ARM926 CPU, run under qemu-arm (optional)
#   make host       -> headless host build (build/rd9_host) used for screenshots/timing
#   make screenshots-> regenerates docs/screenshots/*.png through the host build
#   make video      -> records docs/gameplay.mp4 (scripted play, needs ffmpeg)
#   make clean      -> removes build/ and the generated .tns files
#
# The calculator build needs the Ndless SDK (nspire-g++, genzehn, make-prg) on
# PATH, or NDLESS_SDK pointing at an ndless-sdk checkout that contains
# toolchain/install/bin and bin. See INSTALL.md and tools/setup_ndless_sdk.sh.

EXE        := RetroDiamond9
SRC_DIR    := src
BUILD_DIR  := build
DIST_DIR   := dist

SRCS       := $(shell find $(SRC_DIR) -name '*.cpp' | LC_ALL=C sort)
GAME_SRCS  := $(filter-out $(SRC_DIR)/main.cpp,$(SRCS))
TEST_SRCS  := $(sort $(wildcard tests/*.cpp))

# ---------------------------------------------------------------- Ndless toolchain
ifneq ($(NDLESS_SDK),)
  export PATH := $(NDLESS_SDK)/toolchain/install/bin:$(NDLESS_SDK)/bin:$(PATH)
endif
NSPIRE_GXX := nspire-g++
NSPIRE_LD  := nspire-ld
GENZEHN    := genzehn
MAKE_PRG   := make-prg
OBJDUMP    := arm-none-eabi-objdump
SIZE       := arm-none-eabi-size

COMMON_FLAGS := -std=gnu++17 -Wall -Wextra -Wno-unused-parameter -fno-strict-aliasing \
                -fno-exceptions -fno-rtti -fno-threadsafe-statics -I$(SRC_DIR)
NSPIRE_FLAGS := $(COMMON_FLAGS) -marm -ffunction-sections -fdata-sections
RELEASE_OPT  := -O2 -DNDEBUG
DEBUG_OPT    := -O0 -g -DRD9_DEBUG
NSPIRE_LDFLAGS := -Wl,--gc-sections
ZEHNFLAGS    := --name "$(EXE)" --author "Retro Diamond 9 project" --notice "3D baseball for TI-Nspire CX II" \
                --version 1 --240x320-support true --uses-lcd-blit true --compress

# ---------------------------------------------------------------- host toolchain
HOST_CXX   ?= g++
HOST_FLAGS := $(COMMON_FLAGS) -O2 -g -funsigned-char   # ARM char semantics
HOST_TEST_FLAGS := $(COMMON_FLAGS) -O1 -g -funsigned-char

REL_OBJS   := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/nspire/%.o,$(SRCS))
DBG_OBJS   := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/nspire-debug/%.o,$(SRCS))
HOST_OBJS  := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/host/%.o,$(SRCS))
HOST_GAME_OBJS := $(filter-out $(BUILD_DIR)/host/main.o,$(HOST_OBJS))
TEST_OBJS  := $(patsubst tests/%.cpp,$(BUILD_DIR)/tests/%.o,$(TEST_SRCS))

.PHONY: all release debug test test-arm host screenshots video timing clean check-ctors

all: release

release: $(DIST_DIR)/$(EXE).tns

debug: $(DIST_DIR)/$(EXE)-debug.tns

# ---- calculator objects
$(BUILD_DIR)/nspire/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(NSPIRE_GXX) $(NSPIRE_FLAGS) $(RELEASE_OPT) -MMD -MP -c $< -o $@

$(BUILD_DIR)/nspire-debug/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(NSPIRE_GXX) $(NSPIRE_FLAGS) $(DEBUG_OPT) -MMD -MP -c $< -o $@

$(BUILD_DIR)/$(EXE).elf: $(REL_OBJS)
	$(NSPIRE_LD) $^ -o $@ $(NSPIRE_LDFLAGS)

$(BUILD_DIR)/$(EXE)-debug.elf: $(DBG_OBJS)
	$(NSPIRE_LD) $^ -o $@ $(NSPIRE_LDFLAGS)

# The game deliberately has no C++ static constructors (Ndless startup code
# varies between SDK versions); fail loudly if one sneaks in.
check-ctors: $(BUILD_DIR)/$(EXE).elf
	@if $(OBJDUMP) -h $< | awk '$$2 ~ /^\.(init_array|ctors)$$/ && $$3 !~ /^0+$$/ {found=1} END {exit !found}'; then \
		echo "ERROR: $< contains static constructors (.init_array/.ctors)"; exit 1; \
	else echo "check-ctors: no static constructors"; fi

$(DIST_DIR)/$(EXE).tns: $(BUILD_DIR)/$(EXE).elf check-ctors
	@mkdir -p $(DIST_DIR)
	$(GENZEHN) --input $< --output $(BUILD_DIR)/$(EXE).zehn $(ZEHNFLAGS)
	$(MAKE_PRG) $(BUILD_DIR)/$(EXE).zehn $@
	@$(SIZE) $< || true
	@ls -l $@

$(DIST_DIR)/$(EXE)-debug.tns: $(BUILD_DIR)/$(EXE)-debug.elf
	@mkdir -p $(DIST_DIR)
	$(GENZEHN) --input $< --output $(BUILD_DIR)/$(EXE)-debug.zehn $(ZEHNFLAGS)
	$(MAKE_PRG) $(BUILD_DIR)/$(EXE)-debug.zehn $@
	@ls -l $@

# ---- host build
$(BUILD_DIR)/host/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_FLAGS) -MMD -MP -c $< -o $@

host: $(BUILD_DIR)/rd9_host

$(BUILD_DIR)/rd9_host: $(HOST_OBJS)
	$(HOST_CXX) $^ -o $@

# ---- tests (host)
$(BUILD_DIR)/tests/%.o: tests/%.cpp
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_TEST_FLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/rd9_tests: $(TEST_OBJS) $(HOST_GAME_OBJS)
	$(HOST_CXX) $^ -o $@

test: $(BUILD_DIR)/rd9_tests
	cd $(BUILD_DIR) && ./rd9_tests

# ---- screenshots / host timing
screenshots: $(BUILD_DIR)/rd9_host
	@mkdir -p $(BUILD_DIR)/shots docs/screenshots
	cd $(BUILD_DIR)/shots && rm -f rd9save_*.tns && ../rd9_host --shots .
	python3 tools/ppm_to_png.py $(BUILD_DIR)/shots docs/screenshots

# Raw 320x240 RGB24 frames at 30 FPS from the scripted run, scaled 3x with
# nearest-neighbor so the pixels stay sharp
video: $(BUILD_DIR)/rd9_host
	@mkdir -p $(BUILD_DIR)/video docs
	cd $(BUILD_DIR)/video && rm -f rd9save_*.tns && ../rd9_host --video - | \
		ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgb24 -s 320x240 -r 30 -i - \
		-vf scale=960:720:flags=neighbor -c:v libx264 -preset slow -crf 23 -pix_fmt yuv420p \
		-movflags +faststart ../../docs/gameplay.mp4

timing: $(BUILD_DIR)/rd9_host
	@mkdir -p $(BUILD_DIR)/shots
	cd $(BUILD_DIR)/shots && ../rd9_host --timing

# ---- optional: the same tests compiled for the calculator's CPU (ARM926EJ-S,
# soft float) and run under qemu-arm. Needs the Ndless toolchain and qemu-user.
# Slow (soft float under emulation): TEST_FILTER=rules etc. runs a subset.
ARM_CXX   := arm-none-eabi-g++
ARM_CC    := arm-none-eabi-gcc
ARM_FLAGS := -mcpu=arm926ej-s -marm -O2 -fno-strict-aliasing
test-arm:
	@mkdir -p $(BUILD_DIR)/armtest
	$(ARM_CC) $(ARM_FLAGS) -c tests/arm/semihost_shim.c -o $(BUILD_DIR)/armtest/shim.o
	$(ARM_CXX) $(ARM_FLAGS) $(COMMON_FLAGS) -Itests $(GAME_SRCS) $(TEST_SRCS) $(BUILD_DIR)/armtest/shim.o \
		--specs=rdimon.specs -o $(BUILD_DIR)/armtest/rd9_tests_arm
	cd $(BUILD_DIR)/armtest && qemu-arm -cpu arm926 ./rd9_tests_arm $(TEST_FILTER)

clean:
	rm -rf $(BUILD_DIR) $(DIST_DIR)/$(EXE).tns $(DIST_DIR)/$(EXE)-debug.tns

-include $(REL_OBJS:.o=.d) $(DBG_OBJS:.o=.d) $(HOST_OBJS:.o=.d) $(TEST_OBJS:.o=.d)

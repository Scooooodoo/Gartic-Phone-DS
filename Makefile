WONDERFUL_TOOLCHAIN ?= /opt/wonderful
BLOCKSDS ?= $(WONDERFUL_TOOLCHAIN)/thirdparty/blocksds/core
export BLOCKSDS
ARM_PREFIX := $(WONDERFUL_TOOLCHAIN)/toolchain/gcc-arm-none-eabi/bin/arm-none-eabi-
CXX := $(ARM_PREFIX)g++
CC := $(ARM_PREFIX)gcc
SPECS := $(BLOCKSDS)/sys/crts/ds_arm9.specs
ARCH := -mthumb -mcpu=arm946e-s+nofp
INCLUDES := -Iinclude -I$(BLOCKSDS)/libs/libnds/include -I$(BLOCKSDS)/libs/maxmod/include -Ivendor/dswifi/include
COMMON_FLAGS := $(ARCH) -O2 -g -std=gnu++17 -Wall -Wextra -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti -fstack-usage -D__NDS__ -D__BLOCKSDS__ -DARM9 $(INCLUDES) -specs=$(SPECS) $(EXTRA_CXXFLAGS)
# The no-IP library signals local wireless updates through FIFO interrupts.
# Reserve headroom for SDK interrupt dispatch during local wireless play.
LDFLAGS := $(ARCH) -specs=$(SPECS) -Wl,--defsym=__irq_stack_size=0x800 -L$(BLOCKSDS)/libs/libnds/lib -Lvendor/dswifi/lib -Wl,--start-group -ldswifi9_noip -lnds9 -lstdc++ -Wl,-lc -Wl,--end-group
SOURCES := $(wildcard source/*.cpp)
HOST_OBJECTS := $(patsubst source/%.cpp,build/host/%.o,$(SOURCES))
GUEST_OBJECTS := $(patsubst source/%.cpp,build/guest/%.o,$(SOURCES))
# Whole-program elimination keeps the complete guest while dropping unused
# helpers. Guest format strings use integers/strings only; retain the full
# integer formatter, including width/precision, without floating-point printf.
GUEST_SIZE_FLAGS := -Os -flto -DPICOLIBC_INTEGER_PRINTF_SCANF
ARM7 := build/arm7.elf
GUEST_ARM7 := build/arm7_guest.elf
WIFI_INPUTS := vendor/dswifi/Makefile.arm7 vendor/dswifi/Makefile.arm9 $(shell find vendor/dswifi/include vendor/dswifi/source vendor/dswifi/mbedtls -type f)
WIFI9 := vendor/dswifi/lib/libdswifi9_noip.a
WIFI7 := vendor/dswifi/lib/libdswifi7.a
NDSTOOL := $(BLOCKSDS)/tools/ndstool/ndstool
HOST := release/GarticPhoneDS.nds
GUEST := release/GarticPhoneDS_Guest.nds
# Private build inputs, never needed on the console. Either the exact source
# station or a prepared bundle can be supplied. With neither, Local Play builds
# normally and Download Play reports that it is not bundled.
DOWNLOAD_STATION ?=
DOWNLOAD_BUNDLE ?=
DOWNLOAD_OBJECT := build/host/download_resource.o

.PHONY: all clean test FORCE
all: $(HOST) $(GUEST)

build/host/%.o: source/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(COMMON_FLAGS) -MMD -MP -c $< -o $@
build/guest/%.o: source/%.cpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(COMMON_FLAGS) $(GUEST_SIZE_FLAGS) -DGARTIC_GUEST -MMD -MP -c $< -o $@

build/host.elf: $(HOST_OBJECTS) $(DOWNLOAD_OBJECT) $(WIFI9)
	$(CXX) $(HOST_OBJECTS) $(DOWNLOAD_OBJECT) $(LDFLAGS) -lnds9 -lc -Wl,-Map,build/host.map -o $@
build/guest.elf: $(GUEST_OBJECTS) $(WIFI9) Makefile
	$(CXX) $(GUEST_OBJECTS) $(LDFLAGS) $(GUEST_SIZE_FLAGS) -Wl,-Map,build/guest.map -o $@

$(HOST): build/host.elf $(ARM7) assets/icon.gif Makefile tools/stamp_rom_title.py
	@mkdir -p release
	$(NDSTOOL) -c $@ -9 $< -7 $(ARM7) -b assets/icon.gif "Gartic Phone DS"
	python3 tools/stamp_rom_title.py $@
$(GUEST): build/guest.elf $(GUEST_ARM7) assets/icon.gif Makefile tools/stamp_rom_title.py
	@mkdir -p release
	$(NDSTOOL) -c $@ -9 $< -7 $(GUEST_ARM7) -b assets/icon.gif "Gartic Phone DS"
	python3 tools/stamp_rom_title.py $@

# Validate against the freshly built, resource-free guest. The generator only
# changes outputs when their contents change, including changes of input path
# or build mode, so parallel/incremental builds cannot keep a stale guest.
build/download_resource.s: $(GUEST) tools/embed_download_play.py tools/prepare_download_play.py tools/haxxstation_loader.py tools/station_codec.py FORCE
	python3 tools/embed_download_play.py --guest "$(GUEST)" --output "$@" --station "$(DOWNLOAD_STATION)" --bundle "$(DOWNLOAD_BUNDLE)"
$(DOWNLOAD_OBJECT): build/download_resource.s
	@mkdir -p $(@D)
	$(CC) $(ARCH) -c $< -o $@

test: $(GUEST)
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/transport.cpp source/session.cpp source/session_modes.cpp source/session_chat.cpp source/mii_photo.cpp source/mii_presets.cpp source/mii.cpp tests/core_tests.cpp -o tests/core_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/core_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude source/core.cpp source/modes.cpp source/transport.cpp source/session.cpp source/session_modes.cpp source/session_chat.cpp source/download_play.cpp source/station_codec.cpp source/download_broadcast.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_presets.cpp source/mii_import.cpp source/mii_storage.cpp source/wii_mii.cpp source/keyboard.cpp source/app.cpp source/app_modes.cpp source/app_chat.cpp source/app_results.cpp source/app_gallery.cpp source/app_signal.cpp source/drawing_storage.cpp source/app_profile.cpp source/mii_editor.cpp tests/fake_radio.cpp -fno-access-control tests/app_tests.cpp -o tests/app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/app_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -DGARTIC_GUEST -Itests/stubs -Iinclude source/core.cpp source/modes.cpp source/transport.cpp source/session.cpp source/session_modes.cpp source/session_chat.cpp source/download_play.cpp source/station_codec.cpp source/download_broadcast.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_presets.cpp source/mii_import.cpp source/mii_storage.cpp source/wii_mii.cpp source/keyboard.cpp source/app.cpp source/app_modes.cpp source/app_chat.cpp source/app_results.cpp source/app_gallery.cpp source/app_signal.cpp source/drawing_storage.cpp source/app_profile.cpp source/mii_editor.cpp tests/fake_radio.cpp tests/guest_ui_tests.cpp -o tests/guest_ui_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/guest_ui_tests
	python3 tests/prepare_download_play_tests.py
	python3 tests/embed_download_play_tests.py
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/download_play.cpp source/station_codec.cpp tests/download_play_tests.cpp -o tests/download_play_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_play_tests build/download_play_test_fixture.bin
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/download_play.cpp source/station_codec.cpp source/download_broadcast.cpp tests/download_broadcast_tests.cpp -o tests/download_broadcast_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_broadcast_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/download_play.cpp source/station_codec.cpp tests/download_bootstrap_tests.cpp -o tests/download_bootstrap_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_bootstrap_tests build/download_play_test_fixture.bin
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-pointer-to-int-cast -fsanitize=address,undefined -fno-omit-frame-pointer -DARM9 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source vendor/dswifi/source/arm9/ntr/multiplayer.c tests/dswifi_tests.c -o tests/dswifi_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/dswifi_tests
	$(MAKE) test-download-radio
.PHONY: test-full-download-audit test-download-control-acks
test-full-download-audit: $(GUEST)
	python3 tests/prepare_download_play_tests.py
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/download_play.cpp source/station_codec.cpp source/download_broadcast.cpp tests/full_download_audit.cpp -o tests/full_download_audit
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/full_download_audit $(if $(DOWNLOAD_BUNDLE),$(DOWNLOAD_BUNDLE),build/download_play_test_fixture.bin)
test-download-control-acks:
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/download_play.cpp source/station_codec.cpp source/download_broadcast.cpp tests/download_control_ack_tests.cpp -o tests/download_control_ack_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_control_ack_tests
test: test-download-control-acks test-full-download-audit
.PHONY: test-download-radio
.PHONY: test-download-pacing
test-download-pacing:
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude tests/download_pacing_tests.cpp -o tests/download_pacing_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_pacing_tests
test: test-download-pacing
.PHONY: test-mii-ui
test-download-radio:
	@mkdir -p build
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-pointer-to-int-cast -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -Wno-int-to-pointer-cast -DARM9 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/download_tx_tests.c -o tests/download_tx_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_tx_tests
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-pointer-to-int-cast -ffunction-sections -fdata-sections -fsanitize=address,undefined -DARM9 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source -c vendor/dswifi/source/arm9/ntr/multiplayer.c -o build/download_radio_dispatch.o
	python3 tests/prepare_download_play_tests.py
	python3 -c 'from pathlib import Path; p=Path("build/download_play_test_fixture.bin"); Path("build/download_radio_fixture.s").write_text(".section .rodata\n.global gp_download_bundle\ngp_download_bundle:\n.incbin \""+str(p.resolve())+"\"\n.global gp_download_bundle_size\ngp_download_bundle_size:\n.long "+str(p.stat().st_size)+"\n.section .note.GNU-stack,\"\",@progbits\n")'
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -DARM9 -Itests/dswifi_stubs -Iinclude -Ivendor/dswifi/include -Ivendor/dswifi/source source/core.cpp source/modes.cpp source/download_play.cpp source/station_codec.cpp source/download_broadcast.cpp source/radio.cpp source/wii_radio.cpp source/wii_mii.cpp source/mii_import.cpp tests/download_radio_tests.cpp build/download_radio_dispatch.o build/download_radio_fixture.s -o tests/download_radio_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_radio_tests
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -DARM7 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/download_cmd_tests.c -o tests/download_cmd_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_cmd_tests
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -DARM7 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/download_association_tests.c -o tests/download_association_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_association_tests
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -DARM7 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/download_filter_tests.c -o tests/download_filter_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_filter_tests
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -DARM7 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/download_rx_tests.c -o tests/download_rx_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_rx_tests
	$(MAKE) test-download-queue-race

.PHONY: test-download-queue-race
test-download-queue-race:
	@mkdir -p build
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -DARM7 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/download_queue_race_tests.c -o tests/download_queue_race_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_queue_race_tests
clean:
	rm -rf build release/GarticPhoneDS.nds release/GarticPhoneDS_Guest.nds tests/mii_editor_tests tests/core_tests tests/app_tests tests/guest_ui_tests tests/mii_render_tests tests/wii_mii_tests tests/wii_association_tests tests/wii_app_tests tests/nintendo_beacon_tests tests/nintendo_signal_tests tests/download_play_tests tests/dswifi_tests tests/download_radio_tests tests/download_cmd_tests tests/download_association_tests tests/download_tx_tests tests/download_bootstrap_tests tests/download_broadcast_tests tests/download_filter_tests tests/download_rx_tests vendor/dswifi/build vendor/dswifi/lib
-include $(HOST_OBJECTS:.o=.d) $(GUEST_OBJECTS:.o=.d)


$(WIFI9): $(WIFI_INPUTS)
	$(MAKE) -C vendor/dswifi -f Makefile.arm9 BLOCKSDS=$(BLOCKSDS) WONDERFUL_TOOLCHAIN=$(WONDERFUL_TOOLCHAIN)
$(WIFI7): $(WIFI_INPUTS)
	$(MAKE) -C vendor/dswifi -f Makefile.arm7 BLOCKSDS=$(BLOCKSDS) WONDERFUL_TOOLCHAIN=$(WONDERFUL_TOOLCHAIN)
build/arm7.elf: source/arm7/main.c $(WIFI7) Makefile
	@mkdir -p build
	$(CC) -mcpu=arm7tdmi -mthumb -Os -DARM7 -D__NDS__ -DUSE_DSWIFI -Ivendor/dswifi/include -I$(BLOCKSDS)/libs/libnds/include -I$(BLOCKSDS)/libs/maxmod/include -specs=$(BLOCKSDS)/sys/crts/ds_arm7.specs $< -Lvendor/dswifi/lib -L$(BLOCKSDS)/libs/libnds/lib -L$(BLOCKSDS)/libs/maxmod/lib -Wl,--start-group -ldswifi7 -lnds7 -lc -Wl,--end-group -o $@
$(GUEST_ARM7): source/arm7/main.c $(WIFI7) Makefile
	@mkdir -p build
	$(CC) -mcpu=arm7tdmi -mthumb -Os -DARM7 -D__NDS__ -DUSE_DSWIFI -Ivendor/dswifi/include -I$(BLOCKSDS)/libs/libnds/include -specs=$(BLOCKSDS)/sys/crts/ds_arm7.specs $< -Lvendor/dswifi/lib -L$(BLOCKSDS)/libs/libnds/lib -Wl,--start-group -ldswifi7 -lnds7 -lc -Wl,--end-group -o $@

.PHONY: test-wii
test-wii:
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/mii_import.cpp source/wii_mii.cpp tests/wii_mii_tests.cpp -o tests/wii_mii_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/wii_mii_tests
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/nintendo_beacon_tests.c -o tests/nintendo_beacon_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/nintendo_beacon_tests

test: test-wii

.PHONY: test-wii-ui
test-wii-ui:
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude source/core.cpp source/modes.cpp source/transport.cpp source/session.cpp source/session_modes.cpp source/session_chat.cpp source/download_play.cpp source/station_codec.cpp source/download_broadcast.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_presets.cpp source/mii_import.cpp source/mii_storage.cpp source/wii_mii.cpp source/keyboard.cpp source/app.cpp source/app_modes.cpp source/app_chat.cpp source/app_results.cpp source/app_gallery.cpp source/app_signal.cpp source/drawing_storage.cpp source/app_profile.cpp source/mii_editor.cpp tests/fake_radio.cpp tests/wii_app_tests.cpp -o tests/wii_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/wii_app_tests

test: test-wii-ui

.PHONY: test-wii-association
test-wii-association:
	@mkdir -p build
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections -fsanitize=address,undefined -fno-omit-frame-pointer -DARM7 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source -c tests/wii_association_arm7.c -o build/wii_association_arm7.o
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -DARM9 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/wii_association_tests.c build/wii_association_arm7.o -o tests/wii_association_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/wii_association_tests

test: test-wii-association

.PHONY: test-nintendo-signal
test-nintendo-signal:
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -DARM7 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/nintendo_signal_tests.c -o tests/nintendo_signal_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/nintendo_signal_tests

test: test-nintendo-signal

.PHONY: test-mii-editor
test-mii-editor:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude source/core.cpp source/modes.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_presets.cpp source/mii_import.cpp source/mii_editor.cpp tests/mii_editor_tests.cpp -o tests/mii_editor_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/mii_editor_tests

test: test-mii-editor

.PHONY: test-input-audit test-keyboard-app
test-input-audit:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude tests/input_queue_tests.cpp -o build/input_queue_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/input_queue_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/keyboard.cpp tests/keyboard_tests.cpp -o build/keyboard_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/keyboard_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/mii_record.cpp source/mii_import.cpp tests/mii_record_tests.cpp -o build/mii_record_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/mii_record_tests
KEYBOARD_APP_SOURCES := source/core.cpp source/modes.cpp source/transport.cpp source/session.cpp source/session_modes.cpp source/session_chat.cpp source/download_play.cpp source/station_codec.cpp source/download_broadcast.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_presets.cpp source/mii_import.cpp source/mii_storage.cpp source/wii_mii.cpp source/keyboard.cpp source/app.cpp source/app_modes.cpp source/app_chat.cpp source/app_results.cpp source/app_gallery.cpp source/app_signal.cpp source/drawing_storage.cpp source/app_profile.cpp source/mii_editor.cpp tests/fake_radio.cpp tests/keyboard_app_tests.cpp
test-keyboard-app:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(KEYBOARD_APP_SOURCES) -o build/keyboard_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/keyboard_app_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -DGARTIC_GUEST -Itests/stubs -Iinclude $(KEYBOARD_APP_SOURCES) -o build/keyboard_guest_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/keyboard_guest_tests
test: test-input-audit test-keyboard-app

.PHONY: test-drawing-app
DRAWING_APP_SOURCES := $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/drawing_app_tests.cpp
test-drawing-app:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(DRAWING_APP_SOURCES) -o build/drawing_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/drawing_app_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -DGARTIC_GUEST -Itests/stubs -Iinclude $(DRAWING_APP_SOURCES) -o build/drawing_guest_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/drawing_guest_tests
test: test-drawing-app

.PHONY: test-mii-standards
MODE_TEST_SOURCES := source/core.cpp source/modes.cpp source/transport.cpp source/session.cpp source/session_modes.cpp source/session_chat.cpp source/mii_photo.cpp source/mii_presets.cpp source/mii.cpp
.PHONY: test-modes
test-modes:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(MODE_TEST_SOURCES) tests/mode_tests.cpp -o build/mode_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/mode_tests
test: test-modes

.PHONY: test-mode-app test-mode-guest
MODE_APP_SOURCES := $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/mode_app_tests.cpp
test-mode-app:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(MODE_APP_SOURCES) -o build/mode_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/mode_app_tests
test-mode-guest: test-modes
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -DGARTIC_GUEST -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp tests/mode_guest_tests.cpp -o build/mode_guest_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/mode_guest_tests
test: test-mode-app test-mode-guest

.PHONY: test-reconnect
test-reconnect:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(MODE_TEST_SOURCES) tests/reconnect_session_tests.cpp -o build/reconnect_session_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/reconnect_session_tests
test: test-reconnect

.PHONY: test-reconnect-app
test-reconnect-app:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/reconnect_app_tests.cpp -o build/reconnect_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/reconnect_app_tests
test: test-reconnect-app

.PHONY: test-lobby-heads
LOBBY_HEAD_SOURCES := $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/lobby_head_tests.cpp
test-lobby-heads:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(LOBBY_HEAD_SOURCES) -o build/lobby_head_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/lobby_head_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -DGARTIC_GUEST -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(LOBBY_HEAD_SOURCES) -o build/lobby_head_guest_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/lobby_head_guest_tests
test: test-lobby-heads

# Keep the bounded chat implementation small in both native runtimes.
build/host/app_chat.o build/guest/app_chat.o build/host/session_chat.o build/guest/session_chat.o build/host/session.o build/guest/session.o build/host/app.o build/guest/app.o build/host/app_results.o build/host/drawing_storage.o: COMMON_FLAGS += -Os

.PHONY: test-chat
test-chat:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude $(MODE_TEST_SOURCES) tests/chat_session_tests.cpp -o build/chat_session_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/chat_session_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/chat_app_tests.cpp -o build/chat_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/chat_app_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -DGARTIC_GUEST -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/chat_guest_tests.cpp -o build/chat_guest_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/chat_guest_tests
test: test-chat

.PHONY: test-chat-scroll test-drawing-storage
test-chat-scroll:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/chat_scroll_tests.cpp -o build/chat_scroll_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/chat_scroll_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -DGARTIC_GUEST -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/chat_scroll_tests.cpp -o build/chat_scroll_guest_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/chat_scroll_guest_tests
test-drawing-storage:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_import.cpp source/drawing_storage.cpp tests/drawing_storage_tests.cpp -o build/drawing_storage_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/drawing_storage_tests
test: test-chat-scroll test-drawing-storage

.PHONY: test-reveal-export
test-reveal-export:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/reveal_export_app_tests.cpp -o build/reveal_export_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/reveal_export_app_tests
test: test-reveal-export

build/host/app_gallery.o build/host/app_signal.o build/guest/app_signal.o build/host/session_modes.o build/guest/session_modes.o: COMMON_FLAGS += -Os

.PHONY: test-local-signal test-gallery
test-local-signal:
	@mkdir -p build
	gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -DARM7 -Itests/dswifi_stubs -Ivendor/dswifi/include -Ivendor/dswifi/source tests/local_signal_tests.c -o build/local_signal_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/local_signal_tests
test-gallery:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_import.cpp source/drawing_storage.cpp tests/drawing_gallery_tests.cpp -o build/drawing_gallery_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/drawing_gallery_tests
test: test-local-signal test-gallery

.PHONY: test-signal-gallery-app
test-signal-gallery-app:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/signal_gallery_app_tests.cpp -o build/signal_gallery_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/signal_gallery_app_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -DGARTIC_GUEST -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/signal_gallery_app_tests.cpp -o build/signal_gallery_guest_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/signal_gallery_guest_tests
test: test-signal-gallery-app

.PHONY: test-ui-refresh
test-ui-refresh:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/ui_refresh_app_tests.cpp -o build/ui_refresh_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/ui_refresh_app_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -DGARTIC_GUEST -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/ui_refresh_app_tests.cpp -o build/ui_refresh_guest_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/ui_refresh_guest_tests
test: test-ui-refresh

.PHONY: test-saved-animation
test-saved-animation:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_import.cpp source/drawing_storage.cpp tests/saved_animation_tests.cpp -o build/saved_animation_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/saved_animation_tests
test: test-saved-animation

.PHONY: test-drawing-batch
test-drawing-batch:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_import.cpp source/drawing_storage.cpp tests/drawing_batch_tests.cpp -o build/drawing_batch_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/drawing_batch_tests
test: test-drawing-batch

.PHONY: test-signal-reports
test-signal-reports:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/transport.cpp source/session.cpp source/session_modes.cpp source/session_chat.cpp source/mii_photo.cpp source/mii_presets.cpp source/mii.cpp tests/signal_report_tests.cpp -o build/signal_report_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/signal_report_tests
test: test-signal-reports

.PHONY: test-signal-app
test-signal-app:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/signal_app_tests.cpp -o build/signal_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/signal_app_tests
test: test-signal-app

build/host/download_play.o build/host/station_codec.o build/guest/station_codec.o: COMMON_FLAGS += -Os

.PHONY: test-station-codec
test-station-codec: $(GUEST)
	@mkdir -p build
	python3 tests/prepare_download_play_tests.py
	python3 tests/station_codec_tests.py
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude source/core.cpp source/modes.cpp source/station_codec.cpp source/download_play.cpp tests/station_codec_tests.cpp -o build/station_codec_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/station_codec_tests
test: test-station-codec

.PHONY: test-download-view
test-download-view:
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude source/core.cpp source/modes.cpp source/transport.cpp source/session.cpp source/session_modes.cpp source/session_chat.cpp source/download_play.cpp source/station_codec.cpp source/download_broadcast.cpp source/ui.cpp source/drawing_ui.cpp source/mii.cpp source/mii_photo.cpp source/mii_presets.cpp source/mii_import.cpp source/mii_storage.cpp source/wii_mii.cpp source/keyboard.cpp source/app.cpp source/app_modes.cpp source/app_chat.cpp source/app_results.cpp source/app_gallery.cpp source/app_signal.cpp source/drawing_storage.cpp source/app_profile.cpp source/mii_editor.cpp tests/fake_radio.cpp -fno-access-control tests/download_view_tests.cpp -o tests/download_view_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./tests/download_view_tests
test: test-download-view

.PHONY: test-ui-layout
test-ui-layout:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -DGP_UI_LAYOUT_AUDIT -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/ui_layout_audit.cpp -o build/ui_layout_audit
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/ui_layout_audit
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -DGP_UI_LAYOUT_AUDIT -DGARTIC_GUEST -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/ui_layout_audit.cpp -o build/ui_layout_audit_guest
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/ui_layout_audit_guest
test: test-ui-layout

.PHONY: test-power test-download-cadence
test-power:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/power_app_tests.cpp -o build/power_app_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/power_app_tests
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-access-control -fsanitize=address,undefined -fno-omit-frame-pointer -DGARTIC_GUEST -Itests/stubs -Iinclude $(filter-out tests/keyboard_app_tests.cpp,$(KEYBOARD_APP_SOURCES)) tests/power_app_tests.cpp -o build/power_guest_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/power_guest_tests
test-download-cadence:
	@mkdir -p build
	g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude tests/download_cadence_tests.cpp -o build/download_cadence_tests
	ASAN_OPTIONS=$${ASAN_OPTIONS:-detect_leaks=0} ./build/download_cadence_tests
test: test-power test-download-cadence

# SPDX-License-Identifier: MIT
CC ?= cc
PYTHON ?= python3
LAB ?= ../medianav-lab
RETRO ?= build/clang-retro-core-linux-x86_64
WINCE_SDK ?= build/wince-sdk
AA ?= build/medianav-android-auto
BEARSSL ?= build/bearssl-0.6
H264BSD ?= build/h264bsd

RADIO := radio/radio.c radio/micom.c radio/trip.c
MEDIA := media/library.c media/format.c
APP := app/dashboard.c app/raster.c app/audio.c app/radio_page.c app/settings.c app/usb_page.c $(RADIO)
HEADERS := $(wildcard app/*.h radio/*.h media/*.h) third_party/font/glyphs.inc
CFLAGS_APP := -std=c11 -O2 -Wall -Wextra -Werror -Iapp -Iradio -Imedia
CE_TARGET := -target mipsel-pc-wince6.0-gnu -march=mips2 -ffreestanding -fno-builtin -nostdlib

.DELETE_ON_ERROR:
.PHONY: overlay private-overlay wince-appmain test test-private-overlay test-appmain test-bluetooth FORCE

# Only the standalone packaging step receives the secret. Never pass it to the compiler or tests.
ifneq ($(MAKECMDGOALS),private-overlay)
unexport MEDIANAV_UNIT_PEM
endif

overlay: wince-appmain
	@if test -e out; then \
	    extra=$$(find out ! -type d ! \( -type f \( -path out/SHA256SUMS \
	        -o -path "out/Storage Card/System/AppMain.exe" -o -path "out/Storage Card/System/aausb.dll" \
	        -o -path "out/Storage Card/System/gal-root.pem" \) \) -print -quit) && test -z "$$extra" || \
	        { echo "Unexpected files in out/. Use a clean public output directory." >&2; exit 1; }; \
	fi
	install -Dm644 build/rt/AppMain.exe "out/Storage Card/System/AppMain.exe"
	install -Dm644 build/rt/rtaausb.dll "out/Storage Card/System/aausb.dll"
	install -Dm644 "$(RT)/core/tests/data/gal-root.pem" "out/Storage Card/System/gal-root.pem"
	cd out && sha256sum "Storage Card/System/AppMain.exe" "Storage Card/System/aausb.dll" \
	    "Storage Card/System/gal-root.pem" > SHA256SUMS

private-overlay:
	@$(PYTHON) -I tools/private_overlay.py

test-private-overlay:
	$(PYTHON) -I tests/private_overlay.py "$(RT)/core/tests/data/jvc-headunit.crt"

test: build/appmain-ui-test build/radio-test build/trip-test build/rgb565-test build/local-audio-test
	./build/appmain-ui-test
	./build/radio-test
	./build/trip-test
	./build/local-audio-test
	./build/rgb565-test

build:
	mkdir -p $@

build/appmain-ui-test: $(APP) $(HEADERS) tests/appmain_ui.c
build/local-audio-test: $(MEDIA) $(wildcard media/*.h) platform/wince/local_audio.c platform/wince/local_audio.h \
                        platform/wince/directshow.c platform/wince/directshow.h media/tests/local_audio.c media/tests/windows.h Makefile | build
	$(CC) $(CFLAGS_APP) -fshort-wchar -Imedia/tests -Iplatform/wince $(MEDIA) platform/wince/directshow.c media/tests/local_audio.c -o $@
build/radio-test: app/audio.c $(HEADERS) $(RADIO) tests/radio.c
build/trip-test: radio/trip.c $(wildcard radio/*.h) tests/trip.c
build/rgb565-test: projection/rgb565.c projection/rgb565.h tests/rgb565.c
build/appmain-ui-test build/radio-test build/trip-test build/rgb565-test: Makefile | build
	$(CC) $(CFLAGS_APP) -Iprojection $(filter %.c,$^) -o $@

build/libcoredll.a: $(WINCE_SDK)/defs/coredll.def
build/libwave.a: platform/wince/wave.def
build/libole32.a: platform/wince/ole32.def
build/libdriver.a: platform/wince/coredll-extra.def
build/libcoredll.a build/libwave.a build/libdriver.a build/libole32.a: | build
	"$(RETRO)/bin/llvm-dlltool" -m r4000 -d $< -l $@

build/bearssl/libbearssl.a: $(BEARSSL)/Makefile $(wildcard $(BEARSSL)/src/*/*.c $(BEARSSL)/src/*.h $(BEARSSL)/inc/*.h) \
                            platform/wince/include/windows.h platform/wince/include/string.h platform/wince/compat/wincrypt.h Makefile | build
	$(MAKE) -s -B -C "$(BEARSSL)" lib BUILD="$(CURDIR)/build/bearssl" \
	    CC="$(abspath $(RETRO))/bin/clang" AR="$(abspath $(RETRO))/bin/llvm-ar" \
	    CFLAGS="$(CE_TARGET) -O2 -std=c11 -ffunction-sections -fdata-sections \
	        -I$(CURDIR)/platform/wince/include -I$(CURDIR)/platform/wince/compat \
	        -DBR_USE_WIN32_RAND=1 -DBR_USE_WIN32_TIME=0 -DBR_USE_UNIX_TIME=0"

H264_OBJECTS := $(patsubst $(H264BSD)/src/%.c,build/video/%.o,$(wildcard $(H264BSD)/src/*.c))
build/video/%.o: $(H264BSD)/src/%.c $(wildcard $(H264BSD)/src/*.h) platform/wince/compat/memory.h \
                 platform/wince/include/stdlib.h platform/wince/include/string.h Makefile | build
	@mkdir -p $(@D)
	"$(RETRO)/bin/clang" $(CE_TARGET) -O2 -std=c11 -fno-strict-aliasing -ffunction-sections -fdata-sections \
	    -Iplatform/wince/compat -Iplatform/wince/include -c $< -o $@

# Rebuild when AA names another checkout, even if its files are older.
build/core-path: FORCE | build
	@echo '$(abspath $(AA))' | cmp -s - $@ || echo '$(abspath $(AA))' > $@

build/projection-audio.c: $(AA)/platform/windows/audio.c third_party/medianav-android-auto/ce-audio.patch build/core-path | build
	patch --batch --forward --fuzz=0 --reject-file=- --output=$@ $< < $(word 2,$^)


include projection/rt.mk

wince-appmain: build/rt/AppMain.exe build/rt/rtaausb.dll

build/rt/AppMain.exe: Makefile build/libcoredll.a platform/wince/micom_radio.c \
                      $(MEDIA) platform/wince/local_audio.c platform/wince/directshow.c build/libole32.a \
                      $(wildcard platform/wince/*.h platform/wince/include/*.h platform/wince/compat/*.h) \
                      build/libdriver.a $(APP) $(HEADERS) platform/wince/main.c platform/wince/projection_wince.c \
                      $(AA)/platform/wince/wait.c $(AA)/platform/wince/wait.h \
                      projection/video.c projection/rgb565.c $(wildcard projection/*.h) \
                      $(H264BSD)/src/h264bsd_decoder.h $(H264_OBJECTS) \
                      $(AA)/core/aa.h $(AA)/platform/windows/win.h build/projection-audio.c \
                      $(AA)/platform/windows/down3.c $(AA)/platform/windows/down3.h \
                      build/bearssl/libbearssl.a build/libwave.a projection/rt_session.c \
                      platform/wince/accessory_wince.c $(RT)/drivers/au1300/aausb.h $(RT)/drivers/au1300/ehci.h $(RT_LIBS)
	"$(RETRO)/bin/clang" $(CE_TARGET) $(CFLAGS_APP) -DLAB_PROJECTION -Iplatform/wince -Iprojection \
	    -I$(AA)/core -I$(AA)/platform/windows -I$(BEARSSL)/inc -I$(H264BSD)/src \
	    -fno-strict-aliasing -ffunction-sections -fdata-sections -Iplatform/wince/compat \
	    -I$(RT)/drivers/au1300 -isystem $(AA)/platform/wince $(RT_INCLUDES) -Iplatform/wince/include \
	    -fuse-ld=lld $(filter %.c %.o %.a,$^) -Wl,-e,WinMain,--no-insert-timestamp,--gc-sections -o $@

test-appmain: overlay
	@test -f "$(LAB)/tests/appmain.py" && test -f "$(IMAGE)" && test -d "$(SIM)" || \
	    { echo "Set LAB, IMAGE and SIM to the lab checkout, CE kernel and private simulator" >&2; exit 1; }
	PYTHONPATH="$(LAB)/tests:$(LAB)/rom" $(PYTHON) -B tests/emulator.py "$(IMAGE)" "$(SIM)"
	cmp "out/Storage Card/System/AppMain.exe" build/rt/AppMain.exe
	cmp "out/Storage Card/System/aausb.dll" build/rt/rtaausb.dll
	cmp "out/Storage Card/System/gal-root.pem" "$(RT)/core/tests/data/gal-root.pem"

test-bluetooth: overlay
	@test -f "$(IMAGE)" && test -d "$(SIM)" && test -x "$(QEMU_BLUE)" || \
	    { echo "Set IMAGE, SIM and QEMU_BLUE to the CE kernel, simulator and UART0-enabled QEMU" >&2; exit 1; }
	PYTHONPATH="$(LAB)/tests:$(LAB)/rom" $(PYTHON) -B tests/bluetooth.py "$(IMAGE)" "$(SIM)" "$(QEMU_BLUE)"

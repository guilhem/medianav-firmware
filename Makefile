# SPDX-License-Identifier: MIT
PYTHON ?= python3
RETRO ?= build/clang-retro-core-linux-x86_64
WINCE_SDK ?= build/wince-sdk
AA ?= build/medianav-android-auto
BEARSSL ?= build/bearssl-0.6
H264BSD ?= build/h264bsd

RADIO := radio/radio.c radio/micom.c
VEHICLE := vehicle/vehicle.c app/vehicle_page.c
MEDIA := media/library.c media/format.c
APP := app/dashboard.c app/language.c app/raster.c app/widgets.c app/media_page.c app/audio.c app/mix.c app/bluetooth.c app/radio_page.c app/settings.c app/preferences.c app/usb_page.c $(RADIO) $(VEHICLE)
HEADERS := $(wildcard app/*.h radio/*.h vehicle/*.h media/*.h) app/messages.def third_party/font/glyphs.inc
CFLAGS_APP := -std=c11 -O2 -Wall -Wextra -Werror -Iapp -Iradio -Ivehicle -Imedia
CE_TARGET := -target mipsel-pc-wince6.0-gnu -march=mips2 -ffreestanding -fno-builtin -nostdlib

.DELETE_ON_ERROR:
.PHONY: overlay private-overlay wince-appmain FORCE

# Only the standalone packaging step receives the secret. Never pass it to the compiler.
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

build:
	mkdir -p $@

build/libcoredll.a: $(WINCE_SDK)/defs/coredll.def
build/libwave.a: platform/wince/wave.def
build/libole32.a: platform/wince/ole32.def
build/libdriver.a: platform/wince/coredll-extra.def
build/libtoolhelp.a: platform/wince/toolhelp.def
build/libcoredll.a build/libwave.a build/libdriver.a build/libole32.a build/libtoolhelp.a: | build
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

APPMAIN_INPUTS := Makefile build/libcoredll.a platform/wince/micom_radio.c platform/wince/blue_service.c \
                      platform/wince/preferences_wince.c \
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

define link_appmain
	"$(RETRO)/bin/clang" $(CE_TARGET) $(CFLAGS_APP) -DMEDIANAV_PROJECTION -Iplatform/wince -Iprojection \
	    -I$(AA)/core -I$(AA)/platform/windows -I$(BEARSSL)/inc -I$(H264BSD)/src \
	    -fno-strict-aliasing -ffunction-sections -fdata-sections -Iplatform/wince/compat \
	    -I$(RT)/drivers/au1300 -isystem $(AA)/platform/wince $(RT_INCLUDES) -Iplatform/wince/include \
	    -fuse-ld=lld $(filter %.c %.o %.a,$^) -Wl,-e,WinMain,--no-insert-timestamp,--gc-sections -o $@
endef

build/rt/AppMain.exe: $(APPMAIN_INPUTS) platform/wince/policy.c
	$(link_appmain)

build/rt/installed.exe: private CFLAGS_APP += -DMEDIANAV_INSTALL
build/rt/installed.exe: $(APPMAIN_INPUTS) platform/wince/policy.c
	$(link_appmain)

.PHONY: firmware release bundles installer
export STOCK
unexport MEDIANAV_JVC_TEST_PEM
bundles: private export MEDIANAV_JVC_TEST_PEM := $(value MEDIANAV_JVC_TEST_PEM)
firmware release: private export MEDIANAV_UNIT_PEM := $(value MEDIANAV_UNIT_PEM)
PREVIEW_FLAGS := $(CE_TARGET) -Os -Wall -Wextra -Werror -Iplatform/wince/include -fuse-ld=lld \
                 -Wl,-e,WinMain,--no-insert-timestamp,--gc-sections

PREVIEW_FLAGS += -Iplatform/wince -Ibuild/rt -I"$(BEARSSL)/inc"
# LLD's COFF P sets IMAGE_SCN_MEM_NOT_PAGED. Preserve the existing R/W/X
# permissions. Otherwise CE can try to fetch code from a removed stick.
PREVIEW_FLAGS += -Xlinker --Xlink=/section:.text,ERP -Xlinker --Xlink=/section:.rdata,RP \
                 -Xlinker --Xlink=/section:.data,RWP
PREVIEW_COMMON := Makefile platform/wince/stock.c build/rt/stock.h \
                  $(wildcard platform/wince/*.h platform/wince/include/*.h)
PREVIEW_UI := platform/wince/setup.c platform/wince/session.c platform/wince/preview.c \
              platform/wince/micom_radio.c projection/rt_crt.c $(APP) $(HEADERS)
PREVIEW_LIBS := build/bearssl/libbearssl.a build/libdriver.a build/libcoredll.a
PREVIEW_TOOLS := build/rt/Update.exe build/rt/RestoreLG.exe

build/rt/stock.h: tools/firmware.py
	@mkdir -p $(@D)
	$(PYTHON) -I tools/firmware.py stock > $@

build/rt/partner.h: tools/firmware.py build/rt/Update.exe
	$(PYTHON) -I tools/firmware.py partner > $@

build/rt/Update.pe: $(PREVIEW_COMMON) $(PREVIEW_UI) $(PREVIEW_LIBS)
	"$(RETRO)/bin/clang" $(CFLAGS_APP) $(PREVIEW_FLAGS) -DMEDIANAV_PREVIEW $(filter %.c %.a,$^) -o $@

build/rt/RestoreLG.pe: $(PREVIEW_COMMON) platform/wince/restore.c build/rt/partner.h $(PREVIEW_LIBS)
	"$(RETRO)/bin/clang" $(PREVIEW_FLAGS) -std=c11 $(filter %.c %.a,$^) -o $@

$(PREVIEW_TOOLS): %.exe: %.pe tools/firmware.py
	$(PYTHON) -I tools/firmware.py seal $< > $@

firmware release bundles: overlay build/rt/installed.exe
firmware release bundles installer: $(PREVIEW_TOOLS)
	$(PYTHON) -I tools/firmware.py $@

# Permanent installation. KEYS holds the project signing key and is private.
# UNIT optionally names a directory with unit.pem and unit.key.
KEYS ?= private/permanent
UNIT ?=
REVISION ?= 1
P := platform/wince/permanent
PERMANENT_OUT ?= build/permanent
.PHONY: permanent
permanent: $(PERMANENT_OUT)/Special_tool.exe $(PERMANENT_OUT)/Dashboard.exe build/rt/rtaausb.dll
	$(PYTHON) -I tools/permanent.py kit "$(KEYS)" "$(PERMANENT_OUT)" "$(REVISION)" build/rt/rtaausb.dll \
	    "$(RT)/core/tests/data/gal-root.pem" $(if $(UNIT),"$(UNIT)")

# Follow KEYS even when the output directory is reused.
$(PERMANENT_OUT)/issuer.h: FORCE
	@mkdir -p $(@D)
	@$(PYTHON) -I tools/permanent.py issuer "$(KEYS)" > $@.new
	@cmp -s $@.new $@ && rm $@.new || mv $@.new $@

$(PERMANENT_OUT)/Dashboard.exe: private CFLAGS_APP += -DMEDIANAV_INSTALL -DMEDIANAV_SUPERVISED
$(PERMANENT_OUT)/Dashboard.exe: $(APPMAIN_INPUTS) platform/wince/policy.c $(P)/boot.h
	@mkdir -p $(@D)
	$(link_appmain)

$(PERMANENT_OUT)/Launch.exe: $(P)/boot.c $(P)/update.c $(P)/boot.h $(P)/disk.h $(PERMANENT_OUT)/issuer.h \
                             build/rt/stock.h $(PREVIEW_LIBS)
	"$(RETRO)/bin/clang" $(PREVIEW_FLAGS) -std=c11 -I"$(PERMANENT_OUT)" $(filter %.c %.a,$^) -o $@

$(PERMANENT_OUT)/launcher.h: $(PERMANENT_OUT)/Launch.exe tools/permanent.py
	$(PYTHON) -I tools/permanent.py launcher $< > $@

$(PERMANENT_OUT)/Special_tool.exe: $(P)/install.c $(P)/disk.h $(PERMANENT_OUT)/launcher.h build/rt/stock.h \
                                   build/libtoolhelp.a $(PREVIEW_LIBS)
	"$(RETRO)/bin/clang" $(PREVIEW_FLAGS) -std=c11 -I"$(PERMANENT_OUT)" $(filter %.c %.a,$^) -o $@

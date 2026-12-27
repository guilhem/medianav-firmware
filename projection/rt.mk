# SPDX-License-Identifier: GPL-3.0-only
# Windows CE MIPS II build of the pinned rt-androidauto receiver, CE transport and Au1300 driver.
# Include after the Makefile rules. RT is the rt-androidauto-wince checkout, which is only read.
RT ?= build/rt-androidauto-wince
RT_REVISION := f74a1aa1eecc63dd8ccae6c6a5e230302f898ce6
RT_CORE_REVISION := b022672791d803ebffd1f59a85801112bb5c36e8

# For application objects that include the receiver headers.
RT_INCLUDES = -Ibuild/rt/usb -I$(RT)/include -I$(RT)/core/include -isystem build/rt/include \
              -isystem platform/wince/include -isystem platform/wince/compat
# Link in this order, after the application objects.
RT_LIBS := build/rt/receiver.a build/bearssl/libbearssl.a build/libdriver.a build/libcoredll.a

RT_CFLAGS = $(CE_TARGET) -nostdlibinc -O2 -std=c11 -Wall -Wextra -Wpedantic -Werror \
            -ffunction-sections -fdata-sections $(RT_INCLUDES)
RT_CC = "$(RETRO)/bin/clang" $(RT_CFLAGS) -MD -MP -c $< -o $@
RT_HEADERS := build/rt/usb/rtaa_wince.h build/rt/include/time.h build/rt/include/string.h

RT_CORE := framing aoa transport tls_bearssl connection wireless status version
RT_NANOPB := pb_common pb_encode pb_decode
RT_RECEIVER_OBJECTS := $(RT_CORE:%=build/rt/obj/core-%.o) $(RT_NANOPB:%=build/rt/obj/nanopb-%.o) \
    $(addprefix build/rt/obj/,receiver.o aap.pb.o ce-transport.o crt.o)
RT_DRIVER_OBJECTS := $(addprefix build/rt/obj/,aausb.o ehci.o core-aoa.o ce-driver.o)
RT_OBJECTS := $(sort $(RT_RECEIVER_OBJECTS) $(RT_DRIVER_OBJECTS))

.PHONY: rt
rt: build/rt/receiver.a build/rt/rtaausb.dll build/bearssl/libbearssl.a build/libdriver.a build/libcoredll.a

build/rt/obj build/rt/include:
	mkdir -p $@

# Fails on another revision or a modified checkout. Its timestamp changes only when RT does.
build/rt/checkout: FORCE | build/rt/obj
	@head=$$(git -C "$(RT)" rev-parse HEAD) && core=$$(git -C "$(RT)/core" rev-parse HEAD) && \
	    test "$$head $$core" = "$(RT_REVISION) $(RT_CORE_REVISION)" && \
	    git -C "$(RT)" diff --quiet HEAD -- include src drivers && \
	    git -C "$(RT)/core" diff --quiet HEAD -- include src generated third_party/nanopb || \
	    { echo "Expected unmodified RT sources at $(RT_REVISION) with core $(RT_CORE_REVISION)" >&2; exit 1; }; \
	    echo "$(abspath $(RT)) $$head $$core" | cmp -s - $@ || echo "$(abspath $(RT)) $$head $$core" > $@

# Match the Au1300 bulk buffer in both halves of the lab-only transport.
build/rt/usb/rtaa_wince.h: $(RT)/include/rtaa_wince.h build/rt/checkout projection/rt.mk
	mkdir -p $(@D)
	sed 's/^#define RTAA_CE_CHUNK 4096u$$/#define RTAA_CE_CHUNK 16384u/' $< > $@

# CE has no time(), and the lab headers omit time(), strcmp() and strcpy().
build/rt/include/time.h: projection/rt.mk | build/rt/include
	printf '#pragma once\n#include_next <time.h>\ntime_t time(time_t *);\n' > $@
build/rt/include/string.h: projection/rt.mk | build/rt/include
	printf '#pragma once\n#include_next <string.h>\nint strcmp(const char *, const char *);\nchar *strcpy(char *, const char *);\n' > $@

$(RT_OBJECTS): build/rt/checkout projection/rt.mk $(RT_HEADERS) | build/rt/obj

build/rt/obj/core-version.o: RT_CFLAGS += -DRTAA_BUILD_GIT_SHA='"$(RT_CORE_REVISION)"'
build/rt/obj/core-%.o: $(RT)/core/src/%.c
	$(RT_CC) -I$(RT)/core/generated -I$(RT)/core/third_party/nanopb
build/rt/obj/nanopb-%.o: $(RT)/core/third_party/nanopb/%.c
	$(RT_CC)
build/rt/obj/aap.pb.o: $(RT)/core/generated/aap.pb.c
	$(RT_CC) -I$(RT)/core/third_party/nanopb
build/rt/obj/receiver.o: projection/rt_receiver.c
	$(RT_CC) -I$(RT)/core/src -I$(RT)/core/generated -I$(RT)/core/third_party/nanopb
build/rt/obj/ce-transport.o: $(RT)/src/transport.c
	$(RT_CC)
build/rt/obj/ce-driver.o: $(RT)/src/driver.c
	$(RT_CC)
build/rt/obj/crt.o: projection/rt_crt.c
	$(RT_CC)
build/rt/obj/aausb.o: projection/rt_driver.c projection/rt_driver.h
	$(RT_CC) -I$(RT)/drivers/au1300
build/rt/obj/ehci.o: $(RT)/drivers/au1300/ehci.c
	$(RT_CC)

build/rt/obj/core-tls_bearssl.o: RT_CFLAGS += -I$(BEARSSL)/inc

build/rt/receiver.a: $(RT_RECEIVER_OBJECTS)
	rm -f $@
	"$(RETRO)/bin/llvm-ar" rcs $@ $^

build/rt/coredll.a: $(RT)/drivers/au1300/coredll.def build/rt/checkout
	"$(RETRO)/bin/llvm-dlltool" -m r4000 -d $< -l $@

# Keep the upstream name: its length keeps the MIPS export tables aligned.
build/rt/rtaausb.dll: $(RT_DRIVER_OBJECTS) $(RT)/drivers/au1300/aausb.def build/rt/coredll.a build/libcoredll.a
	"$(RETRO)/bin/clang" $(CE_TARGET) -fuse-ld=lld -shared $(filter %.o %.def %.a,$^) \
	    -Wl,-e,DllMain,--no-insert-timestamp,--gc-sections -o $@

-include $(RT_OBJECTS:.o=.d)

# SPDX-License-Identifier: GPL-3.0-only
# Windows CE MIPS II build of the pinned rt-androidauto receiver, CE transport and Au1300 driver.
# RT is the rt-androidauto-wince checkout, which is only read.
RT ?= build/rt-androidauto-wince
RT_REVISION := 389e112f919488a84b87a60e33794fb902c95e4f
RT_CORE_REVISION := 89fbfa50ce4685d6793c3234cec4c666046e85ba

# The application and the driver share the Au1300's 16 KiB transfer size.
RT_INCLUDES = -DRTAA_CE_CHUNK=16384u -I$(RT)/include -I$(RT)/core/include \
              -isystem platform/wince/include -isystem platform/wince/compat
# Link in this order, after the application objects.
RT_LIBS := build/rt/receiver.a build/bearssl/libbearssl.a build/libdriver.a build/libcoredll.a

RT_CFLAGS = $(CE_TARGET) -nostdlibinc -O2 -std=c11 -Wall -Wextra -Wpedantic -Werror \
            -ffunction-sections -fdata-sections $(RT_INCLUDES)
RT_CC = "$(RETRO)/bin/clang" $(RT_CFLAGS) -MD -MP -c $< -o $@

RT_CORE := receiver framing aoa transport tls_bearssl connection wireless status version
RT_NANOPB := pb_common pb_encode pb_decode
RT_RECEIVER_OBJECTS := $(RT_CORE:%=build/rt/obj/core-%.o) $(RT_NANOPB:%=build/rt/obj/nanopb-%.o) \
    $(addprefix build/rt/obj/,aap.pb.o ce-transport.o crt.o)
RT_DRIVER_OBJECTS := $(addprefix build/rt/obj/,au1300-aausb.o au1300-ehci.o core-aoa.o ce-driver.o)
RT_OBJECTS := $(sort $(RT_RECEIVER_OBJECTS) $(RT_DRIVER_OBJECTS))

build/rt/obj:
	mkdir -p $@

# Fails on another revision or a modified checkout. Its timestamp changes only when RT does.
build/rt/checkout: FORCE | build/rt/obj
	@head=$$(git -C "$(RT)" rev-parse HEAD) && core=$$(git -C "$(RT)/core" rev-parse HEAD) && \
	    test "$$head $$core" = "$(RT_REVISION) $(RT_CORE_REVISION)" && \
	    git -C "$(RT)" diff --quiet HEAD -- include src drivers && \
	    git -C "$(RT)/core" diff --quiet HEAD -- include src generated third_party/nanopb tests/data/gal-root.pem || \
	    { echo "Expected unmodified RT sources at $(RT_REVISION) with core $(RT_CORE_REVISION)" >&2; exit 1; }; \
	    echo "$(abspath $(RT)) $$head $$core" | cmp -s - $@ || echo "$(abspath $(RT)) $$head $$core" > $@

$(RT_OBJECTS): build/rt/checkout projection/rt.mk | build/rt/obj

build/rt/obj/core-version.o: RT_CFLAGS += -DRTAA_BUILD_GIT_SHA='"$(RT_CORE_REVISION)"'
build/rt/obj/core-%.o: $(RT)/core/src/%.c
	$(RT_CC) -I$(RT)/core/generated -I$(RT)/core/third_party/nanopb
build/rt/obj/nanopb-%.o: $(RT)/core/third_party/nanopb/%.c
	$(RT_CC)
build/rt/obj/aap.pb.o: $(RT)/core/generated/aap.pb.c
	$(RT_CC) -I$(RT)/core/third_party/nanopb
build/rt/obj/ce-transport.o: $(RT)/src/transport.c
	$(RT_CC)
build/rt/obj/ce-driver.o: $(RT)/src/driver.c
	$(RT_CC)
build/rt/obj/crt.o: projection/rt_crt.c
	$(RT_CC)
build/rt/obj/au1300-%.o: $(RT)/drivers/au1300/%.c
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

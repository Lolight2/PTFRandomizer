TARGET = PTFRandomizer
OBJS = main.o

INCDIR =
CFLAGS = -O2 -G0 -Wall -Wextra -fno-pic -fno-builtin
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1
PRX_EXPORTS = exports.exp
PSP_FW_VERSION = 660

USE_KERNEL_LIBS = 1

LIBDIR =
# Modern PSPSDK links kernel PRXs with -nostdlib. Do not pull in newlib:
# it expects hosted syscalls/locks that a VSH kernel plugin does not provide.
# main.c carries tiny freestanding string/format helpers instead.
# -lgcc is retained only for any compiler-generated arithmetic helpers.
LIBS = -lgcc

PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

.PHONY: dist

dist: all
	@mkdir -p dist
	@cp -f $(TARGET).prx dist/$(TARGET).prx
	@cp -f PTFRandomizer.ini dist/PTFRandomizer.ini
	@mkdir -p PSP_ROOT/seplugins/PTFRandomizer
	@cp -f $(TARGET).prx PSP_ROOT/seplugins/PTFRandomizer/$(TARGET).prx
	@cp -f PTFRandomizer.ini PSP_ROOT/seplugins/PTFRandomizer/PTFRandomizer.ini
	@echo "Built dist/$(TARGET).prx and populated PSP_ROOT/seplugins/PTFRandomizer/"

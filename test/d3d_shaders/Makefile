# Direct3D 11 and 12 take the stages rslc writes for them (d3d_probe.c,
# run_tests.sh): a Windows program, made with MinGW. C89, as the C89 lane
# builds it; rslc as the core builds it.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
# MinGW: MSYS2's own gcc on Windows (CC=gcc), a cross compiler elsewhere
ifeq ($(origin CC),default)
   CC := x86_64-w64-mingw32-gcc
endif
include ../file_io.mk
RSLC_C := $(LRC)/gfx/shaders/rslc_front.c $(LRC)/gfx/shaders/rslc_ir.c \
	$(LRC)/gfx/shaders/rslc_dxbc.c $(LRC)/gfx/shaders/rslc_dxil.c
RSLC_FLAGS := -O1 -I$(LRC)/include -DRSLC_EXTENDED -DRSLC_NO_TEXT

all: d3d_probe.exe

d3d_probe.exe: d3d_probe.c $(RSLC_C) $(SRC)/Cafe/HW/Latte/Renderer/points_gs.h
	$(CC) $(C89_FLAGS) -O1 -I$(SRC) -I$(LRC)/include -c -o d3d_probe.o d3d_probe.c
	for f in $(RSLC_C); do $(CC) $(RSLC_FLAGS) -c -o $$(basename $$f .c).o $$f || exit 1; done
	$(CC) -static -o $@ d3d_probe.o rslc_front.o rslc_ir.o rslc_dxbc.o rslc_dxil.o -ld3d11 -luuid -lm

clean:
	rm -f d3d_probe.exe *.o

.PHONY: all clean

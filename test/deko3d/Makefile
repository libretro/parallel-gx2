# The deko3d renderer's C89 layers on a host deko3d (dk_layers_test.c over
# dk_mock.c): C89, as the C89 lane builds them. DEKO3D_INCLUDE names the
# directory with deko3d.h (devkitPro's deko3d sources' include/, or
# libnx's), which is all of deko3d the test takes.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= cc
include ../file_io.mk
DEKO3D_INCLUDE ?= /opt/devkitpro/libnx/include
DK := $(SRC)/Cafe/HW/Latte/Renderer/Deko3D
FLAGS := -O1 -g -I. -I$(SRC)/Cafe/HW/Latte/Renderer -I$(LRC)/include -isystem $(DEP)/Vulkan-Headers/include \
	-isystem $(DEKO3D_INCLUDE)
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer -fno-sanitize-recover=all
endif
UNITS := dk_layers_test.c dk_mock.c $(DK)/dk_glsl.c $(DK)/dk_format.c $(DK)/dk_state.c $(DK)/dk_device.c \
	$(DK)/dk_bind.c $(DK)/dk_buffer.c $(DK)/dk_texture.c $(DK)/dk_present.c $(DK)/dk_dksh.c \
	$(SRC)/Cafe/HW/Latte/Renderer/granule_heap.c

dk_layers_test$(EXE): $(UNITS) $(wildcard $(DK)/*.h) dk_mock.h
	$(CC) $(C89_FLAGS) $(FLAGS) -o $@ $(UNITS)

clean:
	rm -f dk_layers_test dk_layers_test.exe

.PHONY: clean

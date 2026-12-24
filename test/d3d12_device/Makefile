# The Direct3D 12 renderer's device layer on a runtime (d3d12_device_test.c,
# d3d12_buffer_test.c, d3d12_state_test.c, d3d12_texture_test.c,
# d3d12_copy_test.c, d3d12_bind_test.c, d3d12_motion_test.c, run_tests.sh):
# a Windows program, made with MinGW. C89, as the C89 lane builds it; rslc
# as the core builds it. d3d12.dll is loaded at run time, as the core finds
# it (the frontend's).
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
# MinGW: MSYS2's own gcc on Windows (CC=gcc), a cross compiler elsewhere
ifeq ($(origin CC),default)
   CC := x86_64-w64-mingw32-gcc
endif
include ../file_io.mk
D12 := $(SRC)/Cafe/HW/Latte/Renderer/D3D12
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include -isystem $(DEP)/Vulkan-Headers/include -DVK_NO_PROTOTYPES
RSLC := $(LRC)/gfx/shaders/rslc_front.c $(LRC)/gfx/shaders/rslc_ir.c $(LRC)/gfx/shaders/rslc_dxbc.c \
	$(LRC)/gfx/shaders/rslc_dxil.c
UNITS := d3d12_device_test.c d3d12_buffer_test.c d3d12_state_test.c d3d12_texture_test.c d3d12_copy_test.c \
	d3d12_bind_test.c d3d12_motion_test.c $(D12)/d3d12_motion.c $(SRC)/Cafe/HW/Latte/Renderer/glsl_motion.c \
	$(D12)/d3d12_bind.c $(D12)/d3d12_device.c $(D12)/d3d12_copy.c $(SRC)/Cafe/HW/Latte/Renderer/dxgi_copy.c \
	$(D12)/d3d12_present.c $(D12)/d3d12_texture.c $(SRC)/Cafe/HW/Latte/Renderer/dxgi_format.c \
	$(D12)/d3d12_buffer.c $(D12)/d3d12_state.c $(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_state.c \
	$(SRC)/Cafe/HW/Latte/Renderer/granule_heap.c $(SRC)/Cafe/HW/Latte/Renderer/d3d_uniforms.c \
	$(SRC)/Cafe/HW/Latte/Renderer/latte_format.c

d3d12_device_test.exe: $(UNITS) $(RSLC) $(D12)/d3d12_device.h $(D12)/d3d12_present.h $(D12)/d3d12_buffer.h \
	$(D12)/d3d12_state.h $(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_state.h $(SRC)/Cafe/HW/Latte/Renderer/granule_heap.h \
	$(D12)/d3d12_texture.h $(SRC)/Cafe/HW/Latte/Renderer/dxgi_format.h $(D12)/d3d12_copy.h $(D12)/d3d12_bind.h \
	$(SRC)/Cafe/HW/Latte/Renderer/dxgi_copy.h $(D12)/d3d12_motion.h $(SRC)/Cafe/HW/Latte/Renderer/glsl_motion.h \
	$(SRC)/Cafe/HW/Latte/Renderer/d3d_uniforms.h
	for f in $(UNITS); do $(CC) $(C89_FLAGS) $(FLAGS) -c $$f -o $$(basename $$f .c).o || exit 1; done
	for f in $(RSLC); do $(CC) $(FLAGS) -DRSLC_EXTENDED -DRSLC_NO_TEXT -c $$f -o $$(basename $$f .c).o || exit 1; done
	$(CC) -static -o $@ *.o -luuid -lm
	rm -f *.o

clean:
	rm -f d3d12_device_test.exe *.o

.PHONY: clean

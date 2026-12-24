# The Direct3D 11 renderer's device layer on a runtime (d3d11_device_test.c,
# d3d11_present_test.c, d3d11_bind_test.c, d3d11_buffer_test.c, run_tests.sh): a Windows program, made with MinGW. C89, as the C89 lane
# builds it; rslc as the core builds it.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
# MinGW: MSYS2's own gcc on Windows (CC=gcc), a cross compiler elsewhere
ifeq ($(origin CC),default)
   CC := x86_64-w64-mingw32-gcc
endif
include ../file_io.mk
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include -isystem $(DEP)/Vulkan-Headers/include -DVK_NO_PROTOTYPES
RSLC := $(LRC)/gfx/shaders/rslc_front.c $(LRC)/gfx/shaders/rslc_ir.c $(LRC)/gfx/shaders/rslc_dxbc.c \
	$(LRC)/gfx/shaders/rslc_dxil.c
UNITS := d3d11_device_test.c d3d11_present_test.c d3d11_bind_test.c d3d11_buffer_test.c $(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_device.c \
	$(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_state.c $(SRC)/Cafe/HW/Latte/Renderer/latte_format.c \
	$(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_copy.c $(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_present.c \
	$(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_bind.c $(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_buffer.c \
	$(SRC)/Cafe/HW/Latte/Renderer/granule_heap.c $(SRC)/Cafe/HW/Latte/Renderer/dxgi_format.c \
	$(SRC)/Cafe/HW/Latte/Renderer/dxgi_copy.c $(SRC)/Cafe/HW/Latte/Renderer/d3d_uniforms.c

d3d11_device_test.exe: $(UNITS) $(RSLC) $(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_device.h \
	$(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_state.h $(SRC)/Cafe/HW/Latte/Renderer/latte_format.h \
	$(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_copy.h $(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_present.h \
	$(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_bind.h $(SRC)/Cafe/HW/Latte/Renderer/D3D11/d3d11_buffer.h \
	$(SRC)/Cafe/HW/Latte/Renderer/granule_heap.h $(SRC)/Cafe/HW/Latte/Renderer/dxgi_format.h \
	$(SRC)/Cafe/HW/Latte/Renderer/dxgi_copy.h $(SRC)/Cafe/HW/Latte/Renderer/d3d_uniforms.h
	for f in $(UNITS); do $(CC) $(C89_FLAGS) $(FLAGS) -c $$f -o $$(basename $$f .c).o || exit 1; done
	for f in $(RSLC); do $(CC) $(FLAGS) -DRSLC_EXTENDED -DRSLC_NO_TEXT -c $$f -o $$(basename $$f .c).o || exit 1; done
	$(CC) -static -o $@ *.o -ld3d11 -luuid -lm
	rm -f *.o

clean:
	rm -f d3d11_device_test.exe *.o

.PHONY: clean

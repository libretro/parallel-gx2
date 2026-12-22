# The temporal upscaler (upscaler_test.c, run_tests.sh): its rules, a vertex
# shader's motion variant, and the motion vector pass on a Vulkan device.
# C89, as the C89 lane builds it (the Vulkan headers as system headers: MSVC
# takes their comments). SANITIZER=address,undefined or thread.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
include ../file_io.mk
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include -isystem $(DEP)/Vulkan-Headers/include -DVK_NO_PROTOTYPES -DHAVE_THREADS
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
LIBS := -ldl -lpthread -lm
ifneq (,$(findstring mingw,$(CC)))
   LIBS := -static -lm
   EXE := .exe
endif
UNITS := $(SRC)/Cafe/HW/Latte/Renderer/upscaler.c $(SRC)/util/spirv/spirv_motion.c \
	$(SRC)/Cafe/HW/Latte/Renderer/Vulkan/vk_motion.c
RSLC := $(LRC)/gfx/shaders/rslc_front.c $(LRC)/gfx/shaders/rslc_ir.c $(LRC)/gfx/shaders/rslc_dxbc.c \
	$(LRC)/gfx/shaders/rslc_dxil.c
LRC_C := $(LRC)/rthreads/rthreads.c $(LRC)/rthreads/retro_eventcount.c $(SRC)/util/helpers/lf_ring.c

upscaler_test$(EXE): upscaler_test.c $(UNITS) $(RSLC) $(LRC_C) $(SRC)/Cafe/HW/Latte/Renderer/upscaler.h \
	$(SRC)/util/spirv/spirv_motion.h $(SRC)/Cafe/HW/Latte/Renderer/Vulkan/vk_motion.h
	for f in upscaler_test.c $(UNITS); do $(CC) $(C89_FLAGS) $(FLAGS) -c $$f -o $$(basename $$f .c).o || exit 1; done
	for f in $(RSLC); do $(CC) $(FLAGS) -DRSLC_EXTENDED -DRSLC_NO_TEXT -c $$f -o $$(basename $$f .c).o || exit 1; done
	for f in $(LRC_C); do $(CC) $(FLAGS) -std=gnu99 -c $$f -o $$(basename $$f .c).o || exit 1; done
	$(CC) $(FLAGS) *.o $(LIBS) -o $@
	rm -f *.o

clean:
	rm -f upscaler_test$(EXE) *.o variant.spv

.PHONY: clean

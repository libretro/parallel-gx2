# The stages the shader decompiler writes for the deko3d renderer, compiled
# by uam (run_tests.sh), and the modules uam writes read as the renderer
# reads them (dksh_check.c, over Deko3D/dk_dksh.c): C89, as the C89 lane
# builds it.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= cc
include ../file_io.mk
DK := $(SRC)/Cafe/HW/Latte/Renderer/Deko3D

# where deko3d.h is, as ../deko3d has it
DEKO3D_INCLUDE ?= /opt/devkitpro/libnx/include

all: dksh_check$(EXE) baked_check1$(EXE) baked_check2$(EXE)

# the bridge (dk_uam.cpp) against uam's objects from its meson build in
# UAM_SRC/build (tools/build_uam.sh makes it), its main left out
UAM_BUILD ?= $(UAM_SRC)/build
UAM_OBJS = $(filter-out %source_main.cpp.o,$(wildcard $(UAM_BUILD)/uam.p/*.o))
CXX ?= c++
dk_uam_check$(EXE): dk_uam_check.c $(DK)/dk_uam.cpp $(DK)/dk_uam.h $(DK)/dk_dksh.c
	$(CC) $(C89_FLAGS) -O1 -I$(DK) -c -o dk_uam_check.o dk_uam_check.c
	$(CC) $(C89_FLAGS) -O1 -I$(DK) -c -o dk_dksh.o $(DK)/dk_dksh.c
	$(CXX) -std=gnu++17 -O1 -I$(SRC) -I$(UAM_SRC)/source -I$(UAM_SRC)/mesa-imported -I$(UAM_BUILD)/mesa-imported \
		-I$(UAM_BUILD)/mesa-imported/glsl -DDESKTOP -D_USE_MATH_DEFINES -w -c -o dk_uam.o $(DK)/dk_uam.cpp
	$(CXX) -o $@ dk_uam_check.o dk_dksh.o dk_uam.o $(UAM_OBJS) -lm
	rm -f dk_uam_check.o dk_dksh.o dk_uam.o

# the Switch 2's compile (dk_uam2.c): UAM2_SRC is a checkout of
# github.com/ouncebrew/uam2, UAM2RT where its libuam2rt is, built for this
# machine with -Druntime=true
dk_uam2_check$(EXE): dk_uam2_check.c $(DK)/dk_uam2.c $(DK)/dk_uam2.h $(DK)/spv_drako3d.c $(DK)/spv_drako3d.h $(DK)/dk_glsl.c $(DK)/dk_dksh.c
	$(CC) -std=gnu89 -Wall -Wdeclaration-after-statement -O1 -DHAVE_THREADS -DRSLC_EXTENDED -DRSLC_NO_TEXT -I$(DK) -I$(LRC)/include \
		-I$(UAM2_SRC)/include -isystem $(DEKO3D_INCLUDE) -o $@ dk_uam2_check.c $(DK)/dk_uam2.c $(DK)/spv_drako3d.c $(DK)/dk_glsl.c \
		$(DK)/dk_dksh.c $(LRC)/gfx/shaders/rslc_*.c $(LRC)/rthreads/rthreads.c -L$(UAM2RT) -Wl,-rpath,$(UAM2RT) -luam2rt -lpthread -lm

# the presentation's modules made ahead, by uam and by uam2, and whether both
# consoles' still are of the sources there are
OUTPUT := $(SRC)/Cafe/HW/Latte/Renderer/RendererOuputShader.cpp
BAKE_FLAGS := -std=gnu89 -Wall -Wdeclaration-after-statement -O1 -I$(DK) -I$(LRC)/include -isystem $(DEKO3D_INCLUDE)
baked1: bake.c
	$(CC) $(BAKE_FLAGS) -c -o bake.o bake.c
	$(CC) $(BAKE_FLAGS) -c -o bake_glsl.o $(DK)/dk_glsl.c
	$(CC) $(BAKE_FLAGS) -c -o bake_dksh.o $(DK)/dk_dksh.c
	$(CC) $(BAKE_FLAGS) -c -o bake_xxh64.o $(LRC)/encodings/encoding_xxh64.c
	$(CC) $(BAKE_FLAGS) -DDK_BAKED_NONE -c -o bake_baked.o $(DK)/dk_baked.c
	$(CXX) -std=gnu++17 -O1 -I$(SRC) -I$(UAM_SRC)/source -I$(UAM_SRC)/mesa-imported -I$(UAM_BUILD)/mesa-imported \
		-I$(UAM_BUILD)/mesa-imported/glsl -DDESKTOP -D_USE_MATH_DEFINES -w -c -o bake_uam.o $(DK)/dk_uam.cpp
	$(CXX) -o bake1$(EXE) bake.o bake_glsl.o bake_dksh.o bake_xxh64.o bake_baked.o bake_uam.o $(UAM_OBJS) -lm
	rm -f bake.o bake_glsl.o bake_dksh.o bake_xxh64.o bake_baked.o bake_uam.o
	mkdir -p $(DK)/baked
	./bake1$(EXE) $(OUTPUT) $(DK)/baked/switch1.inc
baked2: bake.c
	$(CC) $(BAKE_FLAGS) -D__SWITCH2__ -DDK_BAKED_NONE -DHAVE_THREADS -DRSLC_EXTENDED -DRSLC_NO_TEXT -I$(UAM2_SRC)/include -o bake2$(EXE) bake.c \
		$(DK)/dk_baked.c $(DK)/dk_uam2.c $(DK)/spv_drako3d.c $(DK)/dk_glsl.c $(DK)/dk_dksh.c $(LRC)/gfx/shaders/rslc_*.c \
		$(LRC)/encodings/encoding_xxh64.c $(LRC)/rthreads/rthreads.c -L$(UAM2RT) -Wl,-rpath,$(UAM2RT) -luam2rt -lpthread -lm
	mkdir -p $(DK)/baked
	./bake2$(EXE) $(OUTPUT) $(DK)/baked/switch2.inc

CHECK_SRC := bake.c $(DK)/dk_baked.c $(DK)/dk_dksh.c $(LRC)/encodings/encoding_xxh64.c
baked_check1$(EXE): $(CHECK_SRC) $(DK)/baked/switch1.inc
	$(CC) $(BAKE_FLAGS) -DBAKE_CHECK -o $@ $(CHECK_SRC)
baked_check2$(EXE): $(CHECK_SRC) $(DK)/baked/switch2.inc
	$(CC) $(BAKE_FLAGS) -DBAKE_CHECK -D__SWITCH2__ -o $@ $(CHECK_SRC)

dksh_check$(EXE): dksh_check.c $(DK)/dk_dksh.c $(DK)/dk_dksh.h $(DK)/dk_device.h
	$(CC) $(C89_FLAGS) -O1 -I$(DK) -I$(LRC)/include -isystem $(DEKO3D_INCLUDE) -o $@ dksh_check.c $(DK)/dk_dksh.c

clean:
	rm -f dksh_check dksh_check.exe dk_uam_check dk_uam_check.exe dk_uam2_check dk_uam2_check.exe baked_check1 baked_check1.exe baked_check2 baked_check2.exe bake1 bake1.exe bake2 bake2.exe *.o

.PHONY: all clean baked1 baked2

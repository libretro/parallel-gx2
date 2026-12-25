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

all: dksh_check$(EXE)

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

dksh_check$(EXE): dksh_check.c $(DK)/dk_dksh.c $(DK)/dk_dksh.h $(DK)/dk_device.h
	$(CC) $(C89_FLAGS) -O1 -I$(DK) -I$(LRC)/include -isystem $(DEKO3D_INCLUDE) -o $@ dksh_check.c $(DK)/dk_dksh.c

clean:
	rm -f dksh_check dksh_check.exe dk_uam_check dk_uam_check.exe dk_uam2_check dk_uam2_check.exe *.o

.PHONY: all clean

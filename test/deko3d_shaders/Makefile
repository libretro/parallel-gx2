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

dksh_check$(EXE): dksh_check.c $(DK)/dk_dksh.c $(DK)/dk_dksh.h
	$(CC) $(C89_FLAGS) -O1 -I$(DK) -o $@ dksh_check.c $(DK)/dk_dksh.c

clean:
	rm -f dksh_check dksh_check.exe dk_uam_check dk_uam_check.exe *.o

.PHONY: all clean

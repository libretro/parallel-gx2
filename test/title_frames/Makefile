# The frontend that runs a title in the core and checks its frame
# (frontend.c, run_tests.sh), C89 as the C89 lane builds it. A MinGW
# compiler, or MSYS2's gcc, for Windows, where Direct3D 11 and 12 are run
# too. The title (title/title_frames.rpx) is committed; title/Makefile
# remakes it with devkitPPC and wut.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
include ../file_io.mk
FLAGS := -O1 -g -Wall -Wextra -I$(SRC) -I$(LRC)/include -isystem $(DEP)/Vulkan-Headers/include
LIBS := -ldl -lpthread
ifneq (,$(or $(findstring mingw,$(CC)),$(filter Windows_NT,$(OS))))
   LIBS := -luuid
   EXE := .exe
endif

title_frames$(EXE): frontend.c $(SRC)/libretro/libretro_vulkan.h $(LRC)/include/libretro.h
	$(CC) $(C89_FLAGS) $(FLAGS) frontend.c -o $@ $(LIBS)

clean:
	rm -f title_frames title_frames.exe *.ppm

.PHONY: clean

# AX's frame work (src/Cafe/OS/libs/snd_core/ax_frame.c), in C89 as the C89
# lane builds it, against Cemu's C++ as it was (oracle_frame.inc)
# (run_tests.sh); floats not contracted, as on either side the compiler may
# fuse differently. SANITIZER=address,undefined for the sanitizer run; a MinGW
# compiler for Windows.
#
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
FLAGS := -O2 -g -fno-strict-aliasing -ffp-contract=off -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
   # the C++'s remix sums overflowed as they wrapped; the C's wrap
   ORACLE_FLAGS := -fno-sanitize=signed-integer-overflow
endif
CXXFLAGS_CORE := -I$(SRC)/Cafe -I$(SRC)/Common -I$(SRC)/util -I$(DEP)/Vulkan-Headers/include \
	-I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20 -include $(SRC)/Common/precompiled.h
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/OS/libs/snd_core/ax_frame.c

ax_frame_test$(EXE): ax_frame_test.cpp oracle_wrap.cpp oracle.h oracle_frame.inc $(C_SRC) $(SRC)/Cafe/OS/libs/snd_core/ax_frame.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/ax_frame.o
	$(CXX) $(FLAGS) $(ORACLE_FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c ax_frame_test.cpp -o obj/ax_frame_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -lm -o $@
	rm -rf obj

clean:
	rm -rf ax_frame_test ax_frame_test.exe obj

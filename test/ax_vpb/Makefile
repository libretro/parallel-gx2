# AX's voice parameters (src/Cafe/OS/libs/snd_core/ax_vpb.c), in C89 as the C89
# lane builds it, against Cemu's C++ as it was (oracle_voice.inc)
# (run_tests.sh). SANITIZER=address,undefined for the sanitizer run; a MinGW
# compiler for Windows.
#
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
FLAGS := -O2 -g -fno-strict-aliasing -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
CXXFLAGS_CORE := -I$(SRC)/Cafe -I$(SRC)/Common -I$(SRC)/util -I$(DEP)/Vulkan-Headers/include \
	-I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20 -include $(SRC)/Common/precompiled.h
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/OS/libs/snd_core/ax_vpb.c

ax_vpb_test$(EXE): ax_vpb_test.cpp oracle_wrap.cpp oracle.h oracle_voice.inc $(C_SRC) $(SRC)/Cafe/OS/libs/snd_core/ax_vpb.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/ax_vpb.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c ax_vpb_test.cpp -o obj/ax_vpb_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -lm -o $@
	rm -rf obj

clean:
	rm -rf ax_vpb_test ax_vpb_test.exe obj

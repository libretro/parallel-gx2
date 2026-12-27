# The pads' buttons and the GamePad's touch position
# (src/Cafe/OS/libs/vpad/vpad_input.c, src/input/pad_buttons.c), in C89 as
# the C89 lane builds them, against standalone Cemu's C++ (oracle_vpad.inc)
# (run_tests.sh). SANITIZER=address,undefined for the sanitizer run; a MinGW
# compiler for Windows.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
FLAGS := -O1 -g -fno-strict-aliasing -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
CXXFLAGS_CORE := -I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/OS/libs/vpad/vpad_input.c
PAD_SRC := $(SRC)/input/pad_buttons.c

vpad_test$(EXE): vpad_test.cpp oracle_wrap.cpp oracle.h oracle_vpad.inc $(C_SRC) $(PAD_SRC) $(SRC)/Cafe/OS/libs/vpad/vpad_input.h $(SRC)/input/pad_buttons.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/vpad_input.o
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(PAD_SRC) -o obj/pad_buttons.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c vpad_test.cpp -o obj/vpad_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf vpad_test vpad_test.exe obj

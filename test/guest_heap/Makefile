# The guest's expanded, frame, unit and block heaps
# (src/Cafe/OS/libs/coreinit/guest_heap.c), in C89 as the C89 lane builds
# it, against Cemu's C++ as it was (oracle_*) (run_tests.sh).
# SANITIZER=address,undefined for the sanitizer run; a MinGW compiler for
# Windows.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
FLAGS := -O1 -g -fno-strict-aliasing -I$(SRC) -I$(LRC)/include
ORACLE_FLAGS :=
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
   # the old code shrank a block to a size not a multiple of 4 and read the
   # header after it through a struct; the C reads it unaligned
   ORACLE_FLAGS += -fno-sanitize=alignment
endif
CXXFLAGS_CORE := -I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/OS/libs/coreinit/guest_heap.c
ORACLE := oracle.h oracle_exp.h oracle_exp.cpp oracle_frm.h oracle_frm.cpp oracle_unit.h oracle_unit.cpp oracle_block.h oracle_block.cpp

heap_test$(EXE): heap_test.cpp oracle_wrap.cpp $(ORACLE) $(C_SRC) $(SRC)/Cafe/OS/libs/coreinit/guest_heap.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/guest_heap.o
	$(CXX) $(FLAGS) $(ORACLE_FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c heap_test.cpp -o obj/heap_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf heap_test heap_test.exe obj

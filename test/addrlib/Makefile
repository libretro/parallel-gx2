# The surface address library (src/Cafe/HW/Latte/LatteAddrLib/latte_addrlib.c),
# in C89 as the C89 lane builds it, against Cemu's C++ as it was
# (oracle_addrlib.cpp, oracle_coord.cpp) (run_tests.sh). SANITIZER=
# address,undefined for the sanitizer run; a MinGW compiler for Windows;
# BENCH=1 at run time for the per-pixel timings.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
# -fno-strict-aliasing as the core builds: the old code wrote a uint32
# through an unsigned long * (DWORD under Windows), which GCC dropped
FLAGS := -O2 -g -fno-strict-aliasing -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
CXXFLAGS_CORE := -I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/HW/Latte/LatteAddrLib/latte_addrlib.c

addrlib_test$(EXE): addrlib_test.cpp oracle_wrap.cpp oracle.h oracle_addrlib.h oracle_addrlib.cpp oracle_coord.cpp $(C_SRC) $(SRC)/Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/latte_addrlib.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c addrlib_test.cpp -o obj/addrlib_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf addrlib_test addrlib_test.exe obj

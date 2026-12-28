# The command buffer read ahead (src/Cafe/HW/Latte/Core/pm4_scan.c), in C89 as
# the C89 lane builds it, against Cemu's C++ as it was (oracle_scan.inc)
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
CXXFLAGS_CORE := -include $(SRC)/Common/precompiled.h -I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/HW/Latte/Core/pm4_scan.c

scan_test$(EXE): scan_test.cpp oracle_wrap.cpp oracle.h oracle_scan_h.inc oracle_scan.inc $(C_SRC) $(SRC)/Cafe/HW/Latte/Core/pm4_scan.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/pm4_scan.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c scan_test.cpp -o obj/scan_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf scan_test scan_test.exe obj

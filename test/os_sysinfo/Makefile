# OSGetSystemInfo's record (src/Cafe/OS/libs/coreinit/os_sysinfo.c), in C89 as
# the C89 lane builds it, against Cemu's C++ as it was (oracle_sysinfo.h,
# oracle_sysinfo.inc)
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
C_SRC := $(SRC)/Cafe/OS/libs/coreinit/os_sysinfo.c

sysinfo_test$(EXE): sysinfo_test.cpp oracle_wrap.cpp oracle.h oracle_sysinfo.inc oracle_sysinfo.h $(C_SRC) $(SRC)/Cafe/OS/libs/coreinit/os_sysinfo.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/os_sysinfo.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c sysinfo_test.cpp -o obj/sysinfo_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf sysinfo_test sysinfo_test.exe obj

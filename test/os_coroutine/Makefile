# The guest's coroutines (src/Cafe/OS/libs/coreinit/os_coroutine.c), in C89
# as the C89 lane builds it, against Cemu's C++ as it was
# (oracle_coroutine.inc)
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
C_SRC := $(SRC)/Cafe/OS/libs/coreinit/os_coroutine.c

coroutine_test$(EXE): coroutine_test.cpp oracle_wrap.cpp oracle.h oracle_coroutine.inc $(C_SRC) $(SRC)/Cafe/OS/libs/coreinit/os_coroutine.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/os_coroutine.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c coroutine_test.cpp -o obj/coroutine_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf coroutine_test coroutine_test.exe obj

# The guest's printf (src/Cafe/OS/libs/coreinit/guest_printf.c), in C89 as
# the C89 lane builds it, against Cemu's C++ as it was (oracle_printf.inc,
# oracle_va.inc)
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
C_SRC := $(SRC)/Cafe/OS/libs/coreinit/guest_printf.c

printf_test$(EXE): printf_test.cpp oracle_wrap.cpp oracle.h oracle_printf.inc oracle_va.inc $(C_SRC) $(SRC)/Cafe/OS/libs/coreinit/guest_printf.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/guest_printf.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c printf_test.cpp -o obj/printf_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf printf_test printf_test.exe obj

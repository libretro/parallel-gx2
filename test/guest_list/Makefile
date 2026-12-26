# The guest's MEMList and its heaps' lists and table
# (src/Cafe/OS/libs/coreinit/guest_list.c), in C89 as the C89 lane builds
# it, against Cemu's C++ as it was (oracle_list.inc)
# (run_tests.sh). SANITIZER=address,undefined for the sanitizer run; a MinGW
# compiler for Windows.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
FLAGS := -O1 -g -fno-strict-aliasing -I$(SRC) -I$(LRC)/include
ORACLE_FLAGS :=
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
   # the old code reached a link at an odd offset through a struct; the C
   # reads it unaligned
   ORACLE_FLAGS += -fno-sanitize=alignment
endif
CXXFLAGS_CORE := -I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/OS/libs/coreinit/guest_list.c

list_test$(EXE): list_test.cpp oracle_wrap.cpp oracle.h oracle_list.inc $(C_SRC) $(SRC)/Cafe/OS/libs/coreinit/guest_list.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/guest_list.o
	$(CXX) $(FLAGS) $(ORACLE_FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c list_test.cpp -o obj/list_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf list_test list_test.exe obj

# The guest's OSScreen drawing (src/Cafe/OS/libs/coreinit/os_screen.c and
# os_screen_font.c), in C89 as the C89 lane builds it, against Cemu's C++ as
# it was (oracle_screen.inc, oracle_font.h)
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
C_SRC := $(SRC)/Cafe/OS/libs/coreinit/os_screen.c $(SRC)/Cafe/OS/libs/coreinit/os_screen_font.c

screen_test$(EXE): screen_test.cpp oracle_wrap.cpp oracle.h oracle_screen.inc oracle_font.h $(C_SRC) $(SRC)/Cafe/OS/libs/coreinit/os_screen.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(SRC)/Cafe/OS/libs/coreinit/os_screen.c -o obj/os_screen.o
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(SRC)/Cafe/OS/libs/coreinit/os_screen_font.c -o obj/os_screen_font.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c screen_test.cpp -o obj/screen_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf screen_test screen_test.exe obj

# A vertex attribute format's size and alignment and a fetch shader's program
# hash (src/Cafe/HW/Latte/Core/fetch_fmt.c), in C89 as the C89 lane builds it,
# against Cemu's C++ as it was (oracle_fmt.inc) (run_tests.sh).
# SANITIZER=address,undefined for the sanitizer run; a MinGW compiler for Windows.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
FLAGS := -O1 -g -fno-strict-aliasing -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
CXXFLAGS_CORE := -I$(SRC)/Cafe -I$(SRC)/Common -I$(SRC)/util -I$(DEP)/Vulkan-Headers/include -DENABLE_VULKAN -DVK_NO_PROTOTYPES \
	-I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20 -include $(SRC)/Common/precompiled.h
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/HW/Latte/Core/fetch_fmt.c

fetch_fmt_test$(EXE): fetch_fmt_test.cpp oracle_wrap.cpp oracle.h oracle_fmt.inc $(C_SRC) $(SRC)/Cafe/HW/Latte/Core/fetch_fmt.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/fetch_fmt.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) -std=gnu++20 -c fetch_fmt_test.cpp -o obj/fetch_fmt_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf fetch_fmt_test fetch_fmt_test.exe obj

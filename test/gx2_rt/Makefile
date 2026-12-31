# A GX2ColorBuffer's and GX2DepthBuffer's registers
# (src/Cafe/OS/libs/gx2/gx2_rt.c over gx2_surf.c and latte_addrlib.c), in
# C89 as the C89 lane builds it, against Cemu's C++ as it was
# (oracle_rt.inc) (run_tests.sh). SANITIZER=address,undefined for the
# sanitizer run; a MinGW compiler for Windows.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
FLAGS := -O2 -g -fno-strict-aliasing -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
CXXFLAGS_CORE := -I$(SRC)/Cafe -I$(SRC)/Common -I$(SRC)/util -I$(DEP)/Vulkan-Headers/include \
	-I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20 -include $(SRC)/Common/precompiled.h
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/OS/libs/gx2/gx2_rt.c
SURF := $(SRC)/Cafe/OS/libs/gx2/gx2_surf.c
ADDRLIB := $(SRC)/Cafe/HW/Latte/LatteAddrLib/latte_addrlib.c

gx2_rt_test$(EXE): gx2_rt_test.cpp oracle_wrap.cpp oracle.h oracle_rt.inc oracle_export.inc $(C_SRC) $(SRC)/Cafe/OS/libs/gx2/gx2_rt.h $(SURF) $(ADDRLIB)
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/gx2_rt.o
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(SURF) -o obj/gx2_surf.o
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(ADDRLIB) -o obj/latte_addrlib.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c gx2_rt_test.cpp -o obj/gx2_rt_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf gx2_rt_test gx2_rt_test.exe obj

# GX2's tiling apertures (src/Cafe/OS/libs/gx2/gx2_aper.c), in C89 as the
# C89 lane builds it, with the C address library, against Cemu's C++ as it
# was (oracle_aper.inc, oracle_loader.inc) (run_tests.sh). SANITIZER=address,undefined
# for the sanitizer run; a MinGW compiler for Windows.
#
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
C_SRC := $(SRC)/Cafe/OS/libs/gx2/gx2_aper.c $(SRC)/Cafe/OS/libs/gx2/gx2_surf.c $(SRC)/Cafe/HW/Latte/LatteAddrLib/latte_addrlib.c \
	$(SRC)/Cafe/HW/Latte/Core/latte_texld.c

gx2_aper_test$(EXE): gx2_aper_test.cpp oracle_wrap.cpp oracle.h oracle_aper.inc oracle_loader.inc $(C_SRC) $(SRC)/Cafe/OS/libs/gx2/gx2_aper.h
	mkdir -p obj
	for f in $(C_SRC); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c gx2_aper_test.cpp -o obj/gx2_aper_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -lm -o $@
	rm -rf obj

clean:
	rm -rf gx2_aper_test gx2_aper_test.exe obj

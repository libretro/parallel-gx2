# The texture loader's walk over a surface (src/Cafe/HW/Latte/Core/latte_texld.c)
# and the decoders that convert texels (latte_texdec.c), in C89 as the C89
# lane builds them, with the C address library, against Cemu's C++ as it was
# (oracle_loader.inc, oracle_decoders.inc) (run_tests.sh).
# SANITIZER=address,undefined for the sanitizer run; a MinGW compiler for
# Windows; bench times the copies and decoders against the C++'s.
#
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
FLAGS := -O2 -g -fno-strict-aliasing -I$(SRC) -I$(LRC)/include
# the C89 lane rounds each float operation on its own (ISO C fuses none);
# the C++ the same, or aarch64 fuses its BC ramps' multiply-adds
ORACLE_FLAGS := -ffp-contract=off
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
   # the C++ moved 64-bit texels through unaligned pointers; the C moves bytes
   ORACLE_FLAGS += -fno-sanitize=alignment
endif
CXXFLAGS_CORE := -I$(SRC)/Cafe -I$(SRC)/Common -I$(SRC)/util -I$(DEP)/Vulkan-Headers/include \
	-I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20 -include $(SRC)/Common/precompiled.h
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRC := $(SRC)/Cafe/HW/Latte/Core/latte_texld.c $(SRC)/Cafe/HW/Latte/Core/latte_texdec.c $(SRC)/Cafe/HW/Latte/LatteAddrLib/latte_addrlib.c

texld_test$(EXE): texld_test.cpp oracle_wrap.cpp oracle.h oracle_loader.inc oracle_decoders.inc $(C_SRC) \
	$(SRC)/Cafe/HW/Latte/Core/latte_texld.h $(SRC)/Cafe/HW/Latte/Core/latte_texdec.h
	mkdir -p obj
	for f in $(C_SRC); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CXX) $(FLAGS) $(ORACLE_FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c texld_test.cpp -o obj/texld_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -lm -o $@
	rm -rf obj

clean:
	rm -rf texld_test texld_test.exe obj

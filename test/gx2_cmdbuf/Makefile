# GX2's command buffers: the pool take, padding, submission, display list
# calls and patches (src/Cafe/OS/libs/gx2/gx2_cmdbuf.c), in C89 as the C89
# lane builds it, against Cemu's C++ as it was (oracle_cmd.inc)
# (run_tests.sh). SANITIZER=address,undefined for the sanitizer run; MinGW for Windows.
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
C_SRC := $(SRC)/Cafe/OS/libs/gx2/gx2_cmdbuf.c $(SRC)/Cafe/OS/libs/gx2/gx2_shdr.c

gx2_cmdbuf_test$(EXE): gx2_cmdbuf_test.cpp oracle_wrap.cpp oracle.h oracle_cmd.inc $(C_SRC) $(SRC)/Cafe/OS/libs/gx2/gx2_cmdbuf.h
	mkdir -p obj
	for f in $(C_SRC); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c gx2_cmdbuf_test.cpp -o obj/gx2_cmdbuf_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -lm -o $@
	rm -rf obj

clean:
	rm -rf gx2_cmdbuf_test gx2_cmdbuf_test.exe obj

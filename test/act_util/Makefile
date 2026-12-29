# The account library's slot numbers and bounded strings
# (src/Cafe/OS/libs/nn_act/act_util.c), in C89 as the C89 lane builds it,
# against Cemu's C++ as it was (oracle_act.inc) (run_tests.sh).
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
C_SRC := $(SRC)/Cafe/OS/libs/nn_act/act_util.c

act_util_test$(EXE): act_util_test.cpp oracle_wrap.cpp oracle.h oracle_act.inc $(C_SRC) $(SRC)/Cafe/OS/libs/nn_act/act_util.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_SRC) -o obj/act_util.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) -std=gnu++20 -c act_util_test.cpp -o obj/act_util_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf act_util_test act_util_test.exe obj

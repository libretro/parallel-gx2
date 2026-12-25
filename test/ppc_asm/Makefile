# The PPC assembler and disassembler (src/Cemu/PPCAssembler/ppc_asm.c), in
# C89 as the C89 lane builds it and behind ppcAssembler.h, against Cemu's
# C++ as it was (oracle_asm.cpp) and its own self-test (kat_cases.inc)
# (run_tests.sh). SANITIZER=address,undefined for the sanitizer run; a
# MinGW compiler for Windows.
LRC := ../../dependencies/libretro-common
SRC := ../../src
DEP := ../../dependencies
CC ?= gcc
CXX ?= g++
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
# the old assembler shifts negative values left: UBSan left off its
# translation unit, on for the C and its adapter
ORACLE_FLAGS := $(filter-out -fsanitize=%,$(FLAGS)) $(if $(findstring address,$(SANITIZER)),-fsanitize=address)
CXXFLAGS_CORE := -I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar -std=gnu++20
LIBS := -lm
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRCS := $(SRC)/Cemu/PPCAssembler/ppc_asm.c $(SRC)/Cemu/ExpressionParser/expr_eval.c
HDRS := $(SRC)/Cemu/PPCAssembler/ppc_asm.h $(SRC)/Cemu/PPCAssembler/ppcAssembler.h \
   $(SRC)/Cemu/ExpressionParser/expr_eval.h asm_result.h oracle_asm.h kat_cases.inc

asm_test$(EXE): asm_test.cpp oracle_wrap.cpp oracle_asm.cpp kat_c.cpp $(C_SRCS) $(LRC)/string/rstrtod.c $(HDRS)
	mkdir -p obj
	for f in $(C_SRCS); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CC) $(FLAGS) -c $(LRC)/string/rstrtod.c -o obj/rstrtod.o
	$(CXX) $(ORACLE_FLAGS) $(CXXFLAGS_CORE) -c oracle_wrap.cpp -o obj/oracle_wrap.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c kat_c.cpp -o obj/kat_c.o
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c asm_test.cpp -o obj/asm_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf asm_test asm_test.exe obj

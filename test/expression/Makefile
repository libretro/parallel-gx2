# The expression evaluator (src/Cemu/ExpressionParser/expr_eval.c), in C89
# as the C89 lane builds it (expr_test.c), and behind ExpressionParser.h
# against Cemu's parser as it was (oracle_test.cpp, oracle_parser.h)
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
# the old parser's C++ overflows where the C wraps on purpose: UBSan left
# off its translation unit, on for the C it links
ORACLE_FLAGS := $(filter-out -fsanitize=%,$(FLAGS)) $(if $(findstring address,$(SANITIZER)),-fsanitize=address)
CXXFLAGS_CORE := -I$(DEP)/boost-compat -I$(DEP)/fmt/include -Wno-multichar
LIBS := -lm
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_SRCS := $(SRC)/Cemu/ExpressionParser/expr_eval.c $(LRC)/string/rstrtod.c
HDRS := $(SRC)/Cemu/ExpressionParser/expr_eval.h $(SRC)/Cemu/ExpressionParser/ExpressionParser.h oracle_parser.h

all: expr_test$(EXE) oracle_test$(EXE)

expr_test$(EXE): expr_test.c $(C_SRCS) $(HDRS)
	$(CC) $(FLAGS) $(C89_FLAGS) expr_test.c $(C_SRCS) $(LIBS) -o $@

oracle_test$(EXE): oracle_test.cpp $(C_SRCS) $(HDRS)
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(SRC)/Cemu/ExpressionParser/expr_eval.c -o expr_eval.o
	$(CC) $(FLAGS) -c $(LRC)/string/rstrtod.c -o rstrtod.o
	$(CXX) $(ORACLE_FLAGS) $(CXXFLAGS_CORE) -std=gnu++20 -c oracle_test.cpp -o oracle_test.o
	$(CXX) $(FLAGS) oracle_test.o expr_eval.o rstrtod.o $(LIBS) -o $@
	rm -f expr_eval.o rstrtod.o oracle_test.o

clean:
	rm -f expr_test oracle_test expr_test.exe oracle_test.exe *.o

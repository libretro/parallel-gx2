# The host format a Latte surface format is held in and its decoder
# (latte_format_test.cpp, run_tests.sh); latte_format.c and latte_texdec.c
# as the C89 lane builds them. SANITIZER=address,undefined for the sanitizer
# run.
SRC := ../../src
DEP := ../../dependencies
CXX ?= g++
CC ?= gcc
FLAGS := -O1 -g -I$(SRC) -I$(DEP)/libretro-common/include -isystem $(DEP)/Vulkan-Headers/include
C89_FLAGS := -std=c89 -ansi -pedantic -Werror=pedantic -Werror=declaration-after-statement \
	-Wno-long-long -Wno-variadic-macros -Wall -Wextra -Werror
CXXFLAGS_CORE := -std=gnu++20 -I$(SRC)/Common -I$(DEP)/boost-compat -I$(DEP)/fmt/include \
	-include $(SRC)/Common/precompiled.h
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
ifneq (,$(findstring undefined,$(SANITIZER)))
   FLAGS += -fno-sanitize-recover=undefined
endif

latte_format_test: latte_format_test.cpp $(SRC)/Cafe/HW/Latte/Renderer/latte_format.c \
	$(SRC)/Cafe/HW/Latte/Renderer/latte_format.h $(SRC)/Cafe/HW/Latte/Renderer/LatteFormatDecoder.h \
	$(SRC)/Cafe/HW/Latte/Core/latte_texdec.c $(SRC)/Cafe/HW/Latte/Core/latte_texdec.h
	$(CC) $(C89_FLAGS) $(FLAGS) -c $(SRC)/Cafe/HW/Latte/Renderer/latte_format.c -o latte_format.o
	$(CC) $(C89_FLAGS) $(FLAGS) -c $(SRC)/Cafe/HW/Latte/Core/latte_texdec.c -o latte_texdec.o
	$(CXX) $(CXXFLAGS_CORE) $(FLAGS) -c latte_format_test.cpp -o latte_format_test.o
	$(CXX) $(FLAGS) latte_format_test.o latte_format.o latte_texdec.o -o $@
	rm -f *.o

clean:
	rm -f latte_format_test *.o

.PHONY: clean

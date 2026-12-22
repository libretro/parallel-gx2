# The OpenGL index cache's heap (src/util/VirtualHeap/virtual_heap.c), in
# C89 as the C89 lane builds it (run_tests.sh). SANITIZER=address,undefined
# for the sanitizer run.
LRC := ../../dependencies/libretro-common
SRC := ../../src
CC ?= gcc
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
ifneq (,$(findstring mingw,$(CC)))
   FLAGS += -static
   EXE := .exe
endif
include ../file_io.mk
CORE_SRCS := virtual_heap_test.c $(SRC)/util/VirtualHeap/virtual_heap.c

virtual_heap_test$(EXE): $(CORE_SRCS) $(SRC)/util/VirtualHeap/VirtualHeap.h
	mkdir -p obj
	for f in $(CORE_SRCS); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CC) $(FLAGS) obj/*.o -o $@
	rm -rf obj

clean:
	rm -rf virtual_heap_test virtual_heap_test.exe obj

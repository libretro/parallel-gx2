# Address space and its pages (src/util/MemMapper/host_mem.c), in
# C89 as the C89 lane builds it (run_tests.sh). SANITIZER=address,undefined
# for the sanitizer run. SWITCH=1 is the Switch's (host_mem_switch.c), on
# Linux over a stand-in for its libraries (../switch_sdk).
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
HOST_MEM := $(SRC)/util/MemMapper/host_mem.c
ifeq ($(SWITCH),1)
   HOST_MEM := $(SRC)/util/MemMapper/host_mem_switch.c
   FLAGS += -D__SWITCH__ -I../switch_sdk
   SDK := switch_sdk.o
endif
CORE_SRCS := host_mem_test.c $(HOST_MEM)

host_mem_test$(EXE): $(CORE_SRCS) $(SDK) $(SRC)/util/MemMapper/host_mem.h
	mkdir -p obj
	for f in $(CORE_SRCS); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CC) $(FLAGS) obj/*.o $(SDK) -o $@
	rm -rf obj

switch_sdk.o: ../switch_sdk/switch_sdk.c ../switch_sdk/switch.h
	$(CC) $(FLAGS) -std=gnu99 -c $< -o $@

clean:
	rm -rf host_mem_test host_mem_test.exe switch_sdk.o obj

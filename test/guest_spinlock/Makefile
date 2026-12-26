# The guest's OSSpinLock (src/Cafe/OS/libs/coreinit/guest_spinlock.c, on
# guest_atomic.c), in C89 as the C89 lane builds it (run_tests.sh).
# SANITIZER=address,undefined or thread for the sanitizer runs; a MinGW
# compiler for Windows.
SRC := ../../src
DEP := ../../dependencies
LRC := $(DEP)/libretro-common
CC ?= gcc
CXX ?= g++
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
C_DIR := $(SRC)/Cafe/OS/libs/coreinit

spinlock_test$(EXE): spinlock_test.cpp $(C_DIR)/guest_spinlock.c $(C_DIR)/guest_spinlock.h $(C_DIR)/guest_atomic.c $(C_DIR)/guest_atomic.h
	mkdir -p obj
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_DIR)/guest_spinlock.c -o obj/guest_spinlock.o
	$(CC) $(FLAGS) $(C89_FLAGS) -c $(C_DIR)/guest_atomic.c -o obj/guest_atomic.o
	$(CXX) $(FLAGS) -std=gnu++17 -c spinlock_test.cpp -o obj/spinlock_test.o
	$(CXX) $(FLAGS) obj/*.o $(LIBS) -pthread -o $@
	rm -rf obj

clean:
	rm -rf spinlock_test spinlock_test.exe obj

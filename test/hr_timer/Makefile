# The host's monotonic clock (src/util/highresolutiontimer/hr_timer.c), in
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
CORE_SRCS := hr_timer_test.c $(SRC)/util/highresolutiontimer/hr_timer.c

hr_timer_test$(EXE): $(CORE_SRCS) $(SRC)/util/highresolutiontimer/hr_timer.h
	mkdir -p obj
	for f in $(CORE_SRCS); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CC) $(FLAGS) obj/*.o -o $@
	rm -rf obj

clean:
	rm -rf hr_timer_test hr_timer_test.exe obj

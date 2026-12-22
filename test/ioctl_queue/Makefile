# The deprecated IOSU devices' request queues
# (src/Cafe/IOSU/legacy/ioctl_queue.c), in C89 as the C89 lane builds them,
# with workers parked on six devices while four threads push (run_tests.sh).
# SANITIZER=thread or SANITIZER=address,undefined for the sanitizer runs.
LRC := ../../dependencies/libretro-common
SRC := ../../src
CC ?= gcc
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include -DHAVE_THREADS
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
LIBS := -lpthread
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
LRC_SRCS := $(LRC)/rthreads/rthreads.c $(LRC)/rthreads/retro_eventcount.c \
	$(LRC)/features/features_cpu.c $(LRC)/compat/compat_strl.c $(LRC)/time/rtime.c
CORE_SRCS := ioctl_queue_test.c $(SRC)/Cafe/IOSU/legacy/ioctl_queue.c $(SRC)/util/helpers/lf_ring.c

ioctl_queue_test$(EXE): $(CORE_SRCS) $(LRC_SRCS) $(SRC)/Cafe/IOSU/legacy/ioctl_queue.h $(SRC)/util/helpers/lf_ring.h
	mkdir -p obj
	for f in $(LRC_SRCS); do $(CC) $(FLAGS) -std=gnu99 -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	for f in $(CORE_SRCS); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CC) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf ioctl_queue_test ioctl_queue_test.exe obj

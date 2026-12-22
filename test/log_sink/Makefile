# log.txt (src/Cemu/Logging/log_sink.c) over the use gate, in C89 as the C89
# lane builds it, with eight threads writing while the file is closed and
# opened (run_tests.sh). SANITIZER=thread or SANITIZER=address,undefined for
# the sanitizer runs.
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
	$(LRC)/encodings/encoding_utf.c $(LRC)/compat/compat_strl.c
CORE_SRCS := log_sink_test.c $(SRC)/Cemu/Logging/log_sink.c $(SRC)/util/helpers/use_gate.c

log_sink_test$(EXE): $(CORE_SRCS) $(LRC_SRCS) $(SRC)/Cemu/Logging/log_sink.h $(SRC)/util/helpers/use_gate.h
	mkdir -p obj
	for f in $(LRC_SRCS); do $(CC) $(FLAGS) -std=gnu99 -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	for f in $(CORE_SRCS); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CC) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf log_sink_test log_sink_test.exe obj log_sink_test.txt

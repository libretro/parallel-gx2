# The host side of a crash (src/Common/ExceptionHandler/crash_handler.c and
# elf_symbols.c) over log.txt's sink, in C89 as the C89 lane builds them,
# with crashes in child processes on POSIX (run_tests.sh).
# SANITIZER=address,undefined for the sanitizer run.
LRC := ../../dependencies/libretro-common
SRC := ../../src
CC ?= gcc
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include -DHAVE_THREADS
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
LIBS := -lpthread
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static -ldbghelp
   EXE := .exe
else
   # dladdr
   LIBS += -ldl
endif
include ../file_io.mk
LRC_SRCS := $(LRC)/rthreads/rthreads.c $(LRC)/rthreads/retro_eventcount.c \
	$(LRC)/encodings/encoding_utf.c $(LRC)/compat/compat_strl.c
CORE_SRCS := crash_handler_test.c $(SRC)/Common/ExceptionHandler/crash_handler.c \
	$(SRC)/Common/ExceptionHandler/elf_symbols.c $(SRC)/Cemu/Logging/log_sink.c \
	$(SRC)/util/helpers/use_gate.c
HDRS := $(SRC)/Common/ExceptionHandler/crash_handler.h $(SRC)/Common/ExceptionHandler/elf_symbols.h

crash_handler_test$(EXE): $(CORE_SRCS) $(LRC_SRCS) $(HDRS)
	mkdir -p obj
	for f in $(LRC_SRCS); do $(CC) $(FLAGS) -std=gnu99 -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	for f in $(CORE_SRCS); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CC) $(FLAGS) obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf crash_handler_test crash_handler_test.exe obj crash_handler_test.txt

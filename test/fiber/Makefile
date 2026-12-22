# The fibers' test (run_tests.sh) over src/util/Fiber/host_fiber.c, built as
# the C89 lane builds it: FIBER=unix (ucontext), FIBER=libco (Android's
# backend, on libretro-common's libco) or, with a MinGW compiler or
# FIBER=win, Windows' own fibers. SANITIZER=address,undefined for the
# sanitizer run; ThreadSanitizer does not follow stack switches, so not that.
LRC := ../../dependencies/libretro-common
SRC := ../../src
CXX ?= g++
CC ?= gcc
FIBER ?= unix
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include -DHAVE_THREADS
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer -fno-sanitize-recover=undefined
endif
LIBS := -lpthread
include ../file_io.mk
CORE_C := $(SRC)/util/Fiber/host_fiber.c
LRC_C :=
ifneq (,$(or $(findstring mingw,$(CXX)),$(filter win,$(FIBER))))
   LIBS += -static
   EXE := .exe
else ifeq ($(FIBER),libco)
   # a fiber's fatal report goes to log.txt's sink
   FLAGS += -DHOST_FIBER_LIBCO
   CORE_C += $(SRC)/Cemu/Logging/log_sink.c $(SRC)/util/helpers/use_gate.c
   LRC_C += $(LRC)/libco/libco.c $(LRC)/rthreads/retro_eventcount.c $(LRC)/rthreads/rthreads.c
endif

fiber_test$(EXE): fiber_test.cpp prelude.h $(CORE_C) $(SRC)/util/Fiber/Fiber.h $(SRC)/util/Fiber/host_fiber.h
	mkdir -p obj
	for f in $(LRC_C); do $(CC) $(FLAGS) -DLIBCO_MP -std=gnu11 -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	for f in $(CORE_C); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CXX) $(FLAGS) -include prelude.h -std=gnu++20 fiber_test.cpp obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf fiber_test fiber_test.exe obj

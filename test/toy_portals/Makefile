# The emulated toy portals (src/Cafe/OS/libs/nsyshid/portal_infinity.c,
# portal_dimensions.c, portal_skylander.c, over hid_portal.c), in C89 as the
# C89 lane builds them, against their engines as they were in C++
# (oracle_portals.cpp) (run_tests.sh). SANITIZER=address,undefined or
# SANITIZER=thread for the sanitizer runs; a MinGW compiler for Windows.
LRC := ../../dependencies/libretro-common
SRC := ../../src
CC ?= gcc
CXX ?= g++
FLAGS := -O1 -g -I$(SRC) -I$(LRC)/include -DHAVE_THREADS
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
# the old Dimensions engine loads words through misaligned uint32
# references, which its C replacement reads a byte at a time: the C++ (the
# oracle's) is spared only that check
ORACLE_FLAGS :=
ifneq (,$(findstring undefined,$(SANITIZER)))
   ORACLE_FLAGS := -fno-sanitize=alignment
endif
LIBS := -lpthread
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
NSYSHID := $(SRC)/Cafe/OS/libs/nsyshid
LRC_SRCS := $(LRC)/rthreads/rthreads.c $(LRC)/rthreads/retro_eventcount.c
C_SRCS := $(NSYSHID)/hid_portal.c $(NSYSHID)/portal_infinity.c \
   $(NSYSHID)/portal_dimensions.c $(NSYSHID)/portal_skylander.c \
   $(SRC)/util/helpers/lf_ring.c
HDRS := $(NSYSHID)/hid_portal.h $(NSYSHID)/portal_infinity.h \
   $(NSYSHID)/portal_dimensions.h $(NSYSHID)/portal_skylander.h

portals_test$(EXE): portals_test.cpp oracle_portals.cpp oracle_shim.h $(C_SRCS) $(LRC_SRCS) $(HDRS)
	mkdir -p obj
	for f in $(LRC_SRCS); do $(CC) $(FLAGS) -std=gnu99 -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	for f in $(C_SRCS); do $(CC) $(FLAGS) $(C89_FLAGS) -c $$f -o obj/$$(basename $$f .c).o || exit 1; done
	$(CXX) $(FLAGS) $(ORACLE_FLAGS) -std=gnu++20 portals_test.cpp obj/*.o $(LIBS) -o $@
	rm -rf obj

clean:
	rm -rf portals_test portals_test.exe obj

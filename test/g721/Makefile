# The G.721 codec (src/Cafe/OS/libs/nsyshid/g721/g721.c) and the Xbox 360
# Skylander portal's framing over it (sky_x360.c), in C89 as the C89 lane
# builds them, against the codec as it was (oracle_g721.cpp)
# (run_tests.sh). SANITIZER=address,undefined for the sanitizer run; a
# MinGW compiler for Windows.
LRC := ../../dependencies/libretro-common
SRC := ../../src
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
NSYSHID := $(SRC)/Cafe/OS/libs/nsyshid
C_SRCS := $(NSYSHID)/g721/g721.c $(NSYSHID)/sky_x360.c

g721_test$(EXE): g721_test.cpp oracle_g721.cpp oracle_g721.h oracle_names.h oracle_api.h $(C_SRCS) $(NSYSHID)/g721/g721.h $(NSYSHID)/sky_x360.h
	for f in $(C_SRCS); do $(CC) $(FLAGS) $(C89_FLAGS) -I$(NSYSHID) -c $$f -o $$(basename $$f .c).o || exit 1; done
	$(CXX) $(FLAGS) -I$(NSYSHID) -std=gnu++17 g721_test.cpp oracle_g721.cpp g721.o sky_x360.o $(LIBS) -o $@
	rm -f *.o

clean:
	rm -f g721_test g721_test.exe *.o

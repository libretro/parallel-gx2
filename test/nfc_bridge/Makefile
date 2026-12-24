# The frontend's NFC reader to the title's NFC library
# (src/libretro/nfc_bridge.c), in C89 as the C89 lane builds it
# (run_tests.sh). SANITIZER=address,undefined for the sanitizer run.
LRC := ../../dependencies/libretro-common
SRC := ../../src
CC ?= gcc
FLAGS := -O1 -g -Wall -I$(SRC) -I$(SRC)/libretro -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
LIBS :=
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
CORE_SRCS := nfc_bridge_test.c $(SRC)/libretro/nfc_bridge.c

nfc_bridge_test$(EXE): $(CORE_SRCS) $(SRC)/libretro/nfc_bridge.h
	$(CC) $(FLAGS) $(C89_FLAGS) $(CORE_SRCS) $(LIBS) -o $@

clean:
	rm -rf nfc_bridge_test nfc_bridge_test.exe

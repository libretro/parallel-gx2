# NFC version 0 tags (src/Cafe/OS/libs/nfc/nfc_tag_v0.c, run_tests.sh): read
# and written in place, in C89 as the C89 lane builds it.
# SANITIZER=address,undefined for the sanitizer run.
SRC := ../../src
LRC := ../../dependencies/libretro-common
CC ?= gcc
FLAGS := -O1 -g -Wall -I$(SRC) -I$(LRC)/include
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
LIBS :=
ifneq (,$(findstring mingw,$(CC)))
   LIBS += -static
   EXE := .exe
endif
include ../file_io.mk
NFC := $(SRC)/Cafe/OS/libs/nfc
SRCS := nfc_tag_test.c $(NFC)/nfc_tag_v0.c

nfc_tag_test$(EXE): $(SRCS) $(NFC)/nfc_tag_v0.h
	$(CC) $(FLAGS) $(C89_FLAGS) $(SRCS) $(LIBS) -o $@

clean:
	rm -f nfc_tag_test nfc_tag_test.exe

# The title (main.c) as a Wii U program, with devkitPPC and wut: the
# devkitpro/devkitppc image has both (DEVKITPRO=/opt/devkitpro). The .rpx
# is committed beside this, so the test needs neither; this remakes it.
DEVKITPRO ?= /opt/devkitpro
export DEVKITPRO
WUT := $(DEVKITPRO)/wut
CC := $(DEVKITPRO)/devkitPPC/bin/powerpc-eabi-gcc
ELF2RPL := $(DEVKITPRO)/tools/bin/elf2rpl
FLAGS := -O2 -std=gnu99 -Wall -Wextra -Werror -DESPRESSO -mcpu=750 -meabi -mhard-float \
	-D__WIIU__ -D__WUT__ -isystem $(WUT)/include -ffunction-sections -fdata-sections

title_frames.rpx: main.c shaders.h
	$(CC) $(FLAGS) -c main.c -o main.o
	$(CC) -specs=$(WUT)/share/wut.specs -mcpu=750 -meabi -mhard-float main.o -L$(WUT)/lib -lwut -o title_frames.elf
	$(ELF2RPL) title_frames.elf $@
	rm -f main.o title_frames.elf

clean:
	rm -f main.o title_frames.elf

.PHONY: clean

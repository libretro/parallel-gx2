# The stacks of the Switch's threads (src/Common/switch/thread_stack.c), on
# Linux (run_tests.sh). STATIC=1 with the C++ runtime inside, as a module may
# have it. SANITIZER=address,undefined for the sanitizer run.
CC ?= gcc
CXX ?= g++
FLAGS := -O1 -g
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER)
endif
WRAP := -Wl,--wrap=pthread_create \
	-Wl,--wrap=_ZNSt6thread15_M_start_threadESt10unique_ptrINS_6_StateESt14default_deleteIS1_EEPFvvE
ifeq ($(STATIC),1)
   WRAP += -static-libstdc++
endif

thread_stack_test: thread_stack_test.cpp ../../src/Common/switch/thread_stack.c
	$(CC) $(FLAGS) -std=c89 -pedantic -Wall -Werror -c ../../src/Common/switch/thread_stack.c -o thread_stack.o
	$(CXX) $(FLAGS) -std=gnu++20 thread_stack_test.cpp thread_stack.o $(WRAP) -lpthread -o $@

clean:
	rm -f thread_stack_test thread_stack.o

.PHONY: clean

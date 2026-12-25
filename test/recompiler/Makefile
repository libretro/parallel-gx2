# The PPC recompiler against the interpreter (run_tests.sh): PPC to IML, the
# passes and register allocator, and the compiler's processor's backend, as
# the core builds them. SWITCH=1, for arm64: the Switch's code memory and
# reservations, over a stand-in for its libraries (../switch_sdk).
# SWITCH=2 is the Switch 2's. SANITIZER=address,undefined or SANITIZER=thread for the sanitizer
# runs.
LRC := ../../dependencies/libretro-common
SRC := ../../src
DEP := ../../dependencies
CC ?= gcc
CXX ?= g++
FLAGS := -O1 -g -I$(SRC) -I$(SRC)/Common -I$(SRC)/Cafe -I$(SRC)/util -I$(LRC)/include -DHAVE_THREADS
# what the core's precompiled header and the recompiler's headers want
CXXFLAGS_CORE := -std=gnu++20 -I$(DEP)/boost-compat -I$(DEP)/fmt/include \
	-I$(DEP)/Vulkan-Headers/include -include $(SRC)/Common/precompiled.h \
	-DENABLE_LIBRETRO -DRETRO_CORE -DVK_NO_PROTOTYPES -DENABLE_VULKAN
ifneq ($(SANITIZER),)
   FLAGS += -fsanitize=$(SANITIZER) -fno-omit-frame-pointer
endif
# undefined behaviour fails the run rather than only being reported
ifneq (,$(findstring undefined,$(SANITIZER)))
   FLAGS += -fno-sanitize-recover=undefined
endif
REC := $(SRC)/Cafe/HW/Espresso/Recompiler
ITP := $(SRC)/Cafe/HW/Espresso/Interpreter
ifneq (,$(findstring mingw,$(CXX)))
   LIBS += -static -lntdll
   EXE := .exe
else
   LIBS += -lpthread
endif
ifneq (,$(findstring aarch64,$(shell $(CXX) -dumpmachine)))
   XBYAK := $(DEP)/xbyak_aarch64
   BACKEND := $(REC)/BackendAArch64
   BACKEND_SRCS := $(BACKEND)/BackendAArch64.cpp $(XBYAK)/src/xbyak_aarch64_impl.cpp
   CXXFLAGS_CORE += -I$(XBYAK) -I$(XBYAK)/xbyak_aarch64
else
   BACKEND := $(REC)/BackendX64
   BACKEND_SRCS := $(wildcard $(BACKEND)/*.cpp)
endif
HOST_MEM := $(SRC)/util/MemMapper/host_mem.c
ifneq (,$(filter 1 2,$(SWITCH)))
   CXXFLAGS_CORE += -DTEST_SWITCH
   HOST_MEM := $(SRC)/util/MemMapper/host_mem_switch.c $(BACKEND)/switch_code.c ../switch_sdk/switch_sdk.c
obj/BackendAArch64.o obj/switch_code.o obj/host_mem_switch.o: FLAGS += -D__SWITCH__ $(if $(filter 2,$(SWITCH)),-D__SWITCH2__) -I../switch_sdk
obj/BackendAArch64.o obj/xbyak_aarch64_impl.o: FLAGS += -I$(SRC)/Common/switch/include
else ifneq ($(XBYAK),)
   BACKEND_SRCS += $(XBYAK)/src/util_impl.cpp
endif
CXX_SRCS := recompiler_test.cpp stubs.cpp \
	$(REC)/PPCRecompiler.cpp $(REC)/PPCRecompilerImlGen.cpp $(REC)/PPCRecompilerImlGenFPU.cpp \
	$(REC)/PPCRecompilerIntermediate.cpp $(REC)/PPCRecompilerWorkQueue.cpp \
	$(wildcard $(REC)/IML/*.cpp) $(BACKEND_SRCS) \
	$(wildcard $(ITP)/*.cpp)
C_SRCS := $(REC)/rec_store.c $(SRC)/util/helpers/lf_ring.c $(SRC)/util/helpers/thread_end.c \
	$(SRC)/Common/host_cpu.c $(HOST_MEM) \
	$(LRC)/rthreads/rthreads.c $(LRC)/rthreads/retro_eventcount.c
OBJS := $(addprefix obj/,$(notdir $(CXX_SRCS:.cpp=.o)) $(notdir $(C_SRCS:.c=.o)))
vpath %.cpp . $(REC) $(REC)/IML $(BACKEND) $(XBYAK)/src $(ITP) $(SRC)/Common
vpath %.c ../switch_sdk $(BACKEND) $(REC) $(SRC)/util/helpers $(SRC)/Common $(SRC)/util/MemMapper $(LRC)/rthreads

recompiler_test$(EXE): $(OBJS)
	$(CXX) $(FLAGS) $(OBJS) $(LIBS) -o $@

obj/%.o: %.cpp | obj
	$(CXX) $(FLAGS) $(CXXFLAGS_CORE) -c $< -o $@

obj/%.o: %.c | obj
	$(CC) $(FLAGS) -std=gnu99 -c $< -o $@

obj:
	mkdir -p obj

clean:
	rm -rf obj recompiler_test recompiler_test.exe

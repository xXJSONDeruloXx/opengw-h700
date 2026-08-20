CXX ?= g++
TARGET ?= opengw
BUILD ?= build
CMAKE ?= cmake
GL4ES ?= 0
GL4ES_SOURCE ?= ../gl4es
GL4ES_BUILD ?= $(BUILD)/gl4es
GL4ES_LIB ?= $(GL4ES_SOURCE)/lib/libGL.a
GL4ES_C ?= gcc
GL4ES_CFLAGS ?=

# Optional target-runtime link mode. The muOS device currently provides glibc
# 2.38, while a recent host cross sysroot may resolve newer symbols. Supplying
# TARGET_SYSROOT links directly against the target's copied runtime libraries
# and keeps the executable compatible with the device loader.
TARGET_SYSROOT ?=
TARGET_DYNAMIC_LINKER ?= /lib/ld-linux-aarch64.so.1
TARGET_CRT1 ?= /usr/aarch64-linux-gnu/lib/crt1.o
TARGET_CRTI ?= /usr/aarch64-linux-gnu/lib/crti.o
TARGET_CRTN ?= /usr/aarch64-linux-gnu/lib/crtn.o
TARGET_CRTBEGIN ?= $(shell $(CXX) -print-file-name=crtbeginS.o)
TARGET_CRTEND ?= $(shell $(CXX) -print-file-name=crtendS.o)

SDL2_CFLAGS ?= $(shell pkg-config --cflags sdl2)
SDL2_LIBS ?= $(shell pkg-config --libs sdl2)
GL_LIBS ?= -lGL
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -Wpedantic
CPPFLAGS += -I.
LDFLAGS += -pthread
LDLIBS += $(SDL2_LIBS) $(GL_LIBS)

SOURCES := $(wildcard *.cpp)
OBJECTS := $(patsubst %.cpp,$(BUILD)/%.o,$(SOURCES))
DEPS := $(OBJECTS:.o=.d)

ifeq ($(GL4ES),1)
CPPFLAGS += -DGW_USE_GL4ES -I$(GL4ES_SOURCE)/include
GL_LIBS :=
LDLIBS := $(SDL2_LIBS) -ldl -lm
GL4ES_DEP := $(GL4ES_LIB)
endif

ifneq ($(strip $(TARGET_SYSROOT)),)
TARGET_STARTUP_BEGIN := $(TARGET_CRT1) $(TARGET_CRTI) $(TARGET_CRTBEGIN)
TARGET_STARTUP_END := $(TARGET_CRTEND) $(TARGET_CRTN)
TARGET_RUNTIME_LIBS ?= $(TARGET_SYSROOT)/usr/lib/libstdc++.so.6.0.32 \
	$(TARGET_SYSROOT)/lib/libm.so.6 \
	$(TARGET_SYSROOT)/lib/libdl.so.2 \
	$(TARGET_SYSROOT)/lib/libpthread.so.0 \
	$(TARGET_SYSROOT)/lib/libc.so.6 \
	$(TARGET_SYSROOT)/lib/libgcc_s.so.1
TARGET_LINK_FLAGS := -nostdlib -Wl,--dynamic-linker=$(TARGET_DYNAMIC_LINKER) \
	-Wl,-rpath-link=$(TARGET_SYSROOT)/lib \
	-Wl,-rpath-link=$(TARGET_SYSROOT)/usr/lib -Wl,-z,now \
	-Wl,--allow-shlib-undefined
TARGET_LINK_LIBS := $(SDL2_LIBS) $(TARGET_RUNTIME_LIBS)
else
TARGET_STARTUP_BEGIN :=
TARGET_STARTUP_END :=
TARGET_LINK_FLAGS :=
TARGET_LINK_LIBS := $(LDLIBS)
endif

.PHONY: all clean run test

all: $(TARGET)

$(TARGET): $(OBJECTS) $(GL4ES_DEP)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(TARGET_LINK_FLAGS) -o $@ \
		$(TARGET_STARTUP_BEGIN) $^ $(TARGET_LINK_LIBS) $(TARGET_STARTUP_END)

$(BUILD)/%.o: %.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $(SDL2_CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD):
	mkdir -p $@

$(GL4ES_LIB):
	$(CMAKE) -S $(GL4ES_SOURCE) -B $(GL4ES_BUILD) -G Ninja \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_C_COMPILER=$(GL4ES_C) \
		-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
		-DSTATICLIB=ON -DNOX11=ON -DNOEGL=ON -DNO_LOADER=ON \
		-DNO_INIT_CONSTRUCTOR=ON -DDEFAULT_ES=2 -DGBM=OFF \
		-DUSE_CLOCK=ON -DCMAKE_C_FLAGS="$(GL4ES_CFLAGS)"
	$(CMAKE) --build $(GL4ES_BUILD) --target GL -j2

run: $(TARGET)
	./$(TARGET)

test: $(TARGET)
	@echo "Native host test binary built: $(TARGET)"

clean:
	$(RM) -r $(BUILD) $(TARGET)

-include $(DEPS)

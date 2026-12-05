CXX      := g++
CC       := gcc
AR       := ar
SCANNER  := wayland-scanner

PKG_DEPS := wayland-client wayland-egl egl glesv2 xkbcommon
PKG_CFLAGS := $(shell pkg-config --cflags $(PKG_DEPS))
PKG_LIBS   := $(shell pkg-config --libs $(PKG_DEPS))

XDG_XML := /usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml

CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -O2 -Iinclude -Ibuild/gen $(PKG_CFLAGS)
CFLAGS   := -std=c11 -Wall -Wextra -O2 -Ibuild/gen $(PKG_CFLAGS)

GEN_H := build/gen/xdg-shell-client-protocol.h
GEN_C := build/gen/xdg-shell-protocol.c

LIB_SRCS := \
	src/EasingCurve.cpp \
	src/Animation.cpp \
	src/GLShaderProgram.cpp \
	src/GLFramebufferObject.cpp \
	src/GraphicsEngine.cpp \
	src/GraphicsDisplayWayland.cpp

LIB_OBJS := $(patsubst src/%.cpp,build/obj/%.o,$(LIB_SRCS))
GEN_OBJ  := build/obj/xdg-shell-protocol.o

all: build/libnux-wayland.a build/test_easing_unit build/nux-wayland-test

$(GEN_H): $(XDG_XML)
	@mkdir -p build/gen
	$(SCANNER) client-header $< $@

$(GEN_C): $(XDG_XML)
	@mkdir -p build/gen
	$(SCANNER) private-code $< $@

$(GEN_OBJ): $(GEN_C) $(GEN_H)
	@mkdir -p build/obj
	$(CC) $(CFLAGS) -c $< -o $@

build/obj/GraphicsDisplayWayland.o: src/GraphicsDisplayWayland.cpp $(GEN_H)
	@mkdir -p build/obj
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/obj/%.o: src/%.cpp
	@mkdir -p build/obj
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/libnux-wayland.a: $(LIB_OBJS) $(GEN_OBJ)
	$(AR) rcs $@ $^

build/test_easing_unit: tests/test_easing_unit.cpp build/libnux-wayland.a
	$(CXX) $(CXXFLAGS) $< build/libnux-wayland.a -o $@ $(PKG_LIBS)

build/nux-wayland-test: tests/nux_wayland_test.cpp build/libnux-wayland.a
	$(CXX) $(CXXFLAGS) $< build/libnux-wayland.a -o $@ $(PKG_LIBS)

test: build/test_easing_unit build/nux-wayland-test
	./build/test_easing_unit
	./build/nux-wayland-test --smoke-frames 30

clean:
	rm -rf build

.PHONY: all test clean

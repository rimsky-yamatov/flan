# Build flanc. Cross-build with e.g.  make CC=x86_64-w64-mingw32-gcc OS_TARGET=windows
# or  make CC="zig cc -target aarch64-linux-musl" OS_TARGET=linux
CC ?= cc
AR ?= ar
CFLAGS ?= -O2
RAICHO := third_party/raicho

UNAME := $(shell uname -s 2>/dev/null || echo Windows)
ifndef OS_TARGET
ifeq ($(UNAME),Linux)
OS_TARGET := linux
else ifeq ($(UNAME),Darwin)
OS_TARGET := macos
else
OS_TARGET := windows
endif
endif

ifeq ($(OS_TARGET),windows)
EXE := .exe
LDLIBS := -lm
else
LDLIBS := -lm -lpthread -ldl
endif

B := build/$(OS_TARGET)
SRC := $(wildcard src/*.c)
RSRC := $(wildcard $(RAICHO)/src/*/*.c) $(RAICHO)/host/$(OS_TARGET).c
ALL := -std=c11 -ffp-contract=off -Isrc -I$(RAICHO)/include -I$(RAICHO)/src $(CFLAGS)

.PHONY: all test clean
all: build/flanc$(EXE)

build/flanc$(EXE): $(SRC) $(RSRC) src/flan.h src/gen.h
	@mkdir -p build
	$(CC) $(ALL) $(SRC) $(RSRC) -o $@ $(LDLIBS)

test: build/flanc$(EXE)
	sh tests/run.sh build/flanc$(EXE)

clean:
	rm -rf build

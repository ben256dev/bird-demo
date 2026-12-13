CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c99

TARGET := raylib_2d
SRC := main.c

RAYLIB_RELEASE := raylib-5.5_linux_amd64
RAYLIB_DIR := .deps/$(RAYLIB_RELEASE)
RAYLIB_ARCHIVE := .deps/$(RAYLIB_RELEASE).tar.gz
RAYLIB_URL := https://github.com/raysan5/raylib/releases/download/5.5/$(RAYLIB_RELEASE).tar.gz
RAYLIB_SHA256 := 3d95ef03d5b38dfa55c0a16ca122d382134b078f0e5b270b52fe7eae0549c000
RAYLIB_STATIC := $(RAYLIB_DIR)/lib/libraylib.a

all: $(TARGET)

ifeq ($(shell pkg-config --exists raylib 2>/dev/null && echo yes),yes)
  RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib)
  RAYLIB_LIBS := $(shell pkg-config --libs raylib) -lm
else ifeq ($(shell uname -s)-$(shell uname -m),Linux-x86_64)
  RAYLIB_CFLAGS := -I$(RAYLIB_DIR)/include
  RAYLIB_LIBS := $(RAYLIB_STATIC) -lm -ldl -lpthread -lX11
  $(TARGET): $(RAYLIB_STATIC)
else
  $(TARGET): raylib-required
endif

$(TARGET): $(SRC)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(RAYLIB_CFLAGS) $(LDFLAGS) -o $@ $(SRC) $(RAYLIB_LIBS) $(LDLIBS)

$(RAYLIB_STATIC): $(RAYLIB_ARCHIVE)
	echo "$(RAYLIB_SHA256)  $<" | sha256sum -c -
	tar -xzf $< -C .deps
	touch $@

$(RAYLIB_ARCHIVE):
	mkdir -p .deps
	curl --fail --location --retry 2 -o $@.tmp $(RAYLIB_URL)
	mv $@.tmp $@

raylib-required:
	@echo "Install raylib and make sure pkg-config can find raylib.pc." >&2
	@exit 1

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)

.DELETE_ON_ERROR:
.PHONY: all run clean raylib-required

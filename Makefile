CC ?= cc
AR ?= ar
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -Iinclude
LDFLAGS ?=
TERMINAL_LIBS ?= -lncurses

LIB_NAME := libncurses_easy.a
BUILD_DIR := build
OBJ_DIR := $(BUILD_DIR)/obj
LIB_DIR := $(BUILD_DIR)/lib
SOURCES := src/ncurses_easy.c
OBJECTS := $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(SOURCES))

.PHONY: all clean demo run-demo

all: $(LIB_DIR)/$(LIB_NAME)

$(OBJ_DIR)/%.o: src/%.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB_DIR)/$(LIB_NAME): $(OBJECTS) | $(LIB_DIR)
	$(AR) rcs $@ $^

$(OBJ_DIR):
	@mkdir -p $@

$(LIB_DIR):
	@mkdir -p $@

demo: $(LIB_DIR)/$(LIB_NAME) examples/demo

run-demo: demo
	./examples/demo

examples/demo: examples/demo.c $(LIB_DIR)/$(LIB_NAME)
	$(CC) $(CFLAGS) $< -L$(LIB_DIR) -lncurses_easy $(TERMINAL_LIBS) $(LDFLAGS) -o $@

clean:
	rm -rf $(BUILD_DIR) examples/demo

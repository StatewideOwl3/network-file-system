CC := gcc
CFLAGS := -Wall -Wextra -Wpedantic -std=c11 -g -D_GNU_SOURCE
CPPFLAGS := -I. -I../lib -I../shared
LDFLAGS :=
LDLIBS := -pthread

SRC := main.c input.c command_parser.c utils.c serializing.c
OBJ := $(SRC:%.c=build/%.o)
DEP := $(OBJ:%.o=%.d)
BIN := client

.PHONY: all clean

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) -o $@ $(LDFLAGS) $(LDLIBS)

build/%.o: %.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build:
	mkdir -p $@

clean:
	rm -rf build $(BIN)

# Include dependency files
-include $(DEP)
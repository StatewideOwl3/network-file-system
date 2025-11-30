CC = gcc
CFLAGS = -g -Wall -pthread -Iinclude -I../shared -I../lib
LDFLAGS = -pthread

SRCS = main.c util.c handlers.c funcs.c file_cache.c
OBJS = $(SRCS:.c=.o)
HEADERS = include/handlers.h \
          include/util.h \
		  include/defs.h \
		  include/funcs.h \
		  include/storage_api.h \
		  ../shared/all_com.h \
		  ../lib/macros.h \
		  i
TARGET = storage_server


all: $(TARGET)

$(TARGET): $(OBJS)
	@echo "Linking..."
	$(CC) -o $@ $^ $(LDFLAGS)

%.o: %.c $(HEADERS)
	@echo "Compiling $<..."
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	@echo "Cleaning up..."
	rm -f $(TARGET) $(OBJS)
.PHONY: all clean
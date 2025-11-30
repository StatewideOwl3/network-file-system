# --- Variables ---
CC = gcc
CFLAGS = -g -Wall -pthread -Iinclude -I../shared -I../lib -I../client
LDFLAGS = -pthread

SRCS = ns_client.c client_func.c ../client/serializing.c hashing.c
OBJS = $(SRCS:.c=.o)
HEADERS = include/ns_client.h \
          include/client_func.h \
          ../shared/all_com.h \
          ../shared/client_ns_com.h \
          ../lib/macros.h \
          ../lib/shared.h \
          ../client/serializing.h \
          hashing.h
TARGET = ns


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
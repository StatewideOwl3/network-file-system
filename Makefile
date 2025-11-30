# Global build for client, name server, and storage server
CC := gcc
WARN := -Wall -Wextra -Wpedantic
STD := -std=c11
CFLAGS := -g $(WARN) $(STD) -D_GNU_SOURCE
LDFLAGS := -pthread
LDLIBS := -pthread

BUILD_DIR := build
BIN_DIR := bin

COMMON_CPPFLAGS := -I. -Ilib -Ishared
CLIENT_CPPFLAGS := -Iclient -Ins/include -Istorage/include
NS_CPPFLAGS := -Ins -Ins/include -Iclient -Istorage/include
STORAGE_CPPFLAGS := -Istorage -Istorage/include -Ins/include -Iclient

CLIENT_SOURCES := \
	client/main.c \
	client/input.c \
	client/command_parser.c \
	client/utils.c \
	client/serializing.c \

NS_SOURCES := \
	ns/ns_client.c \
	ns/client_func.c \
	ns/hashing.c \
	ns/storage_func.c

STORAGE_SOURCES := \
	storage/main.c \
	storage/util.c \
	storage/handlers.c \
	storage/funcs.c \
	storage/file_cache.c

CLIENT_OBJS := $(addprefix $(BUILD_DIR)/,$(CLIENT_SOURCES:.c=.o))
NS_OBJS := $(addprefix $(BUILD_DIR)/,$(NS_SOURCES:.c=.o))
STORAGE_OBJS := $(addprefix $(BUILD_DIR)/,$(STORAGE_SOURCES:.c=.o))
ALL_OBJS := $(CLIENT_OBJS) $(NS_OBJS) $(STORAGE_OBJS)
DEPS := $(ALL_OBJS:.o=.d)

BINARIES := $(BIN_DIR)/client $(BIN_DIR)/ns $(BIN_DIR)/storage_server

.PHONY: all client ns storage clean

all: $(BINARIES)

client: $(BIN_DIR)/client
ns: $(BIN_DIR)/ns
storage: $(BIN_DIR)/storage_server

$(BIN_DIR)/client: $(CLIENT_OBJS)
	@mkdir -p $(BIN_DIR)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

$(BIN_DIR)/ns: $(NS_OBJS) $(BUILD_DIR)/client/serializing.o
	@mkdir -p $(BIN_DIR)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

$(BIN_DIR)/storage_server: $(STORAGE_OBJS) $(BUILD_DIR)/client/serializing.o
	@mkdir -p $(BIN_DIR)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

$(CLIENT_OBJS): CPPFLAGS += $(COMMON_CPPFLAGS) $(CLIENT_CPPFLAGS)
$(NS_OBJS): CPPFLAGS += $(COMMON_CPPFLAGS) $(NS_CPPFLAGS)
$(STORAGE_OBJS): CPPFLAGS += $(COMMON_CPPFLAGS) $(STORAGE_CPPFLAGS)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)

-include $(DEPS)

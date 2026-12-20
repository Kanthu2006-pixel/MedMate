ifeq ($(origin CC),default)
    CC := gcc
endif

# Platform detection: Windows (MinGW Winsock2 + CNG) vs Linux/POSIX (sockets + OpenSSL)
ifeq ($(OS),Windows_NT)
    EXE_EXT     := .exe
    CSTD        ?= -std=c11
    CFLAGS      ?= $(CSTD) -Wall -Wextra -Wpedantic -Wshadow -O2
    LDFLAGS     ?= -lws2_32
    SQLITE_FLAGS := -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -DSQLITE_THREADSAFE=1 -DSQLITE_ENABLE_FTS5=0 -include third_party/sqlite/mingw_compat.h
    MKDIR_BUILD := @if not exist "build" mkdir "build"
    RM_BUILD    := @if exist "build" rmdir /s /q "build"
    RUN_PREFIX  := build/
    DEFAULT_DB  := ../database/medmate.db
else
    EXE_EXT     :=
    CSTD        ?= -std=c17
    CFLAGS      ?= $(CSTD) -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -Wshadow -O2 -DMEDMATE_USE_OPENSSL
    LDFLAGS     ?= -lcrypto -lpthread -ldl
    SQLITE_FLAGS := -D_GNU_SOURCE -DSQLITE_THREADSAFE=1 -DSQLITE_ENABLE_FTS5=0
    MKDIR_BUILD := @mkdir -p build
    RM_BUILD    := @rm -rf build
    RUN_PREFIX  := ./build/
    DEFAULT_DB  := ../database/medmate.db
endif

# Vendored SQLite amalgamation (auto-enabled if third_party/sqlite/sqlite3.c exists)
SQLITE_DIR := third_party/sqlite
SQLITE_SRC := $(SQLITE_DIR)/sqlite3.c
SQLITE_OBJ := build/sqlite3.o

SQLITE ?= 1
ifeq ($(SQLITE),1)
    ifneq ($(wildcard $(SQLITE_SRC)),)
        CFLAGS += -DMEDMATE_USE_SQLITE -I$(SQLITE_DIR)
        EXTRA_OBJS := $(SQLITE_OBJ)
    endif
endif

SRC_DIR   := .
TEST_DIR  := ../tests
BUILD_DIR := build

CORE_SRCS := \
	$(SRC_DIR)/expiry.c \
	$(SRC_DIR)/medicine.c \
	$(SRC_DIR)/linked_list.c \
	$(SRC_DIR)/heap.c \
	$(SRC_DIR)/queue.c \
	$(SRC_DIR)/search_sort.c \
	$(SRC_DIR)/dose_tracker.c \
	$(SRC_DIR)/database.c \
	$(SRC_DIR)/auth.c \
	$(SRC_DIR)/json_utils.c \
	$(SRC_DIR)/api.c \
	$(SRC_DIR)/server.c

APP_BIN := $(BUILD_DIR)/medmate$(EXE_EXT)

PHASE1_TESTS := \
	$(BUILD_DIR)/linked_list_test$(EXE_EXT) \
	$(BUILD_DIR)/heap_test$(EXE_EXT) \
	$(BUILD_DIR)/queue_test$(EXE_EXT) \
	$(BUILD_DIR)/expiry_test$(EXE_EXT) \
	$(BUILD_DIR)/search_sort_test$(EXE_EXT) \
	$(BUILD_DIR)/dose_tracker_test$(EXE_EXT)

PHASE2_TESTS := \
	$(BUILD_DIR)/database_test$(EXE_EXT) \
	$(BUILD_DIR)/api_test$(EXE_EXT) \
	$(BUILD_DIR)/auth_test$(EXE_EXT)

TEST_BINS := $(PHASE1_TESTS) $(PHASE2_TESTS)

.PHONY: all app tests test test-phase1 test-phase2 run clean

all: app tests

$(BUILD_DIR):
	$(MKDIR_BUILD)

$(SQLITE_OBJ): $(SQLITE_SRC) | $(BUILD_DIR)
	$(CC) $(CSTD) -O2 $(SQLITE_FLAGS) -w -c $< -o $@

app: $(BUILD_DIR) $(EXTRA_OBJS) $(APP_BIN)

$(APP_BIN): $(CORE_SRCS) $(SRC_DIR)/main.c $(EXTRA_OBJS)
	$(CC) $(CFLAGS) -I$(SRC_DIR) $(CORE_SRCS) $(SRC_DIR)/main.c $(EXTRA_OBJS) -o $@ $(LDFLAGS)

tests: $(BUILD_DIR) $(EXTRA_OBJS) $(TEST_BINS)

$(BUILD_DIR)/%_test$(EXE_EXT): $(TEST_DIR)/%_test.c $(CORE_SRCS) $(EXTRA_OBJS)
	$(CC) $(CFLAGS) -I$(SRC_DIR) $(CORE_SRCS) $< $(EXTRA_OBJS) -o $@ $(LDFLAGS)

test-phase1: $(PHASE1_TESTS)
	@echo --- Running Phase 1 DSA regression tests ---
	$(RUN_PREFIX)linked_list_test$(EXE_EXT)
	$(RUN_PREFIX)heap_test$(EXE_EXT)
	$(RUN_PREFIX)queue_test$(EXE_EXT)
	$(RUN_PREFIX)expiry_test$(EXE_EXT)
	$(RUN_PREFIX)search_sort_test$(EXE_EXT)
	$(RUN_PREFIX)dose_tracker_test$(EXE_EXT)

test-phase2: $(PHASE2_TESTS)
	@echo --- Running Phase 2 SQLite and API tests ---
	$(RUN_PREFIX)database_test$(EXE_EXT)
	$(RUN_PREFIX)api_test$(EXE_EXT)
	$(RUN_PREFIX)auth_test$(EXE_EXT)

test: test-phase1 test-phase2
	@echo --- All MedMate tests PASSED ---

run: app
	$(RUN_PREFIX)medmate$(EXE_EXT) --server --port 8080 --db $(DEFAULT_DB)

clean:
	$(RM_BUILD)

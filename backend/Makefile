ifeq ($(origin CC),default)
    CC := gcc
endif
# Use C11 by default for MinGW GCC 6.3.0 compatibility; override with CSTD=-std=c17 on GCC 8+.
CSTD     ?= -std=c11
CFLAGS   ?= $(CSTD) -Wall -Wextra -Wpedantic -Wshadow -O2
LDFLAGS  ?= -lws2_32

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

APP_BIN := $(BUILD_DIR)/medmate.exe

PHASE1_TESTS := \
	$(BUILD_DIR)/linked_list_test.exe \
	$(BUILD_DIR)/heap_test.exe \
	$(BUILD_DIR)/queue_test.exe \
	$(BUILD_DIR)/expiry_test.exe \
	$(BUILD_DIR)/search_sort_test.exe \
	$(BUILD_DIR)/dose_tracker_test.exe

PHASE2_TESTS := \
	$(BUILD_DIR)/database_test.exe \
	$(BUILD_DIR)/api_test.exe \
	$(BUILD_DIR)/auth_test.exe

TEST_BINS := $(PHASE1_TESTS) $(PHASE2_TESTS)

.PHONY: all app tests test test-phase1 test-phase2 run clean

all: app tests

$(BUILD_DIR):
	@if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"

# Compile SQLite amalgamation once with relaxed warning flags (third-party code).
# Target Windows 7 (0x0601) so MinGW 6.3.0 exposes WINAPI SRWLOCK prototypes.
$(SQLITE_OBJ): $(SQLITE_SRC) | $(BUILD_DIR)
	$(CC) $(CSTD) -O2 -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -DSQLITE_THREADSAFE=1 -DSQLITE_ENABLE_FTS5=0 -include $(SQLITE_DIR)/mingw_compat.h -w -c $< -o $@

app: $(BUILD_DIR) $(EXTRA_OBJS) $(APP_BIN)

$(APP_BIN): $(CORE_SRCS) $(SRC_DIR)/main.c $(EXTRA_OBJS)
	$(CC) $(CFLAGS) -I$(SRC_DIR) $(CORE_SRCS) $(SRC_DIR)/main.c $(EXTRA_OBJS) -o $@ $(LDFLAGS)

tests: $(BUILD_DIR) $(EXTRA_OBJS) $(TEST_BINS)

$(BUILD_DIR)/%_test.exe: $(TEST_DIR)/%_test.c $(CORE_SRCS) $(EXTRA_OBJS)
	$(CC) $(CFLAGS) -I$(SRC_DIR) $(CORE_SRCS) $< $(EXTRA_OBJS) -o $@ $(LDFLAGS)

test-phase1: $(PHASE1_TESTS)
	@echo --- Running Phase 1 DSA regression tests ---
	$(BUILD_DIR)\linked_list_test.exe
	$(BUILD_DIR)\heap_test.exe
	$(BUILD_DIR)\queue_test.exe
	$(BUILD_DIR)\expiry_test.exe
	$(BUILD_DIR)\search_sort_test.exe
	$(BUILD_DIR)\dose_tracker_test.exe

test-phase2: $(PHASE2_TESTS)
	@echo --- Running Phase 2 SQLite and API tests ---
	$(BUILD_DIR)\database_test.exe
	$(BUILD_DIR)\api_test.exe
	$(BUILD_DIR)\auth_test.exe

test: test-phase1 test-phase2
	@echo --- All MedMate Phase 1 + Phase 2 tests PASSED ---

run: app
	$(BUILD_DIR)\medmate.exe --server --port 8080 --db ..\database\medmate.db

clean:
	@if exist "$(BUILD_DIR)" rmdir /s /q "$(BUILD_DIR)"

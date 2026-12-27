
CC = gcc

TARGET = v1_test
TEST_TARGET = tests/test_v1

YYJSON_DIR = third_party/yyjson/src
YYJSON_SOURCE = $(YYJSON_DIR)/yyjson.c
YYJSON_HEADER = $(YYJSON_DIR)/yyjson.h

APP_SOURCES = \
	src/main.c \
	$(YYJSON_SOURCE)

APP_HEADERS = \
	src/v1.h \
	$(YYJSON_HEADER)

TEST_SOURCE = tests/test_v1.c

TEST_HEADERS = \
	src/main.c \
	src/v1.h \
	$(YYJSON_HEADER)

CPPFLAGS = -I$(YYJSON_DIR)

CFLAGS = -Wall -Wextra -Wpedantic -std=c11 -O0 -g

# Default: build the application.
all: $(TARGET)

# Build the application.
$(TARGET): $(APP_SOURCES) $(APP_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(APP_SOURCES) -o $@

# Build white-box tests.
# test_v1.c includes ../src/main.c itself, so do not compile main.c again.
$(TEST_TARGET): $(TEST_SOURCE) $(TEST_HEADERS) $(YYJSON_SOURCE)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TEST_SOURCE) $(YYJSON_SOURCE) -o $@

# Run the application.
run: $(TARGET)
	./$(TARGET)

# Build and run tests.
test: $(TEST_TARGET)
	./$(TEST_TARGET)

# Run benchmarks using the benchmark Makefile.
benchmark:
	$(MAKE) -C benchmark run

# Clean generated files.
clean:
	rm -f $(TARGET) $(TEST_TARGET)
	$(MAKE) -C benchmark clean

.PHONY: all run test benchmark clean

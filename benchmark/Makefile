 
CC = gcc
 
ROOT = ..
TARGET = benchmark
 
SOURCES = \
	benchmark.c \
	v1_adapter.c \
	$(ROOT)/src/main.c \
	$(ROOT)/third_party/yyjson/src/yyjson.c
 
CFLAGS = -O2 -Wall -Wextra -std=c11 \
	-DV1_NO_MAIN \
	-I$(ROOT)/src \
	-I$(ROOT)/third_party/yyjson/src
 
# Route allocations through the counters in benchmark.c
LDFLAGS = -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free
 
all: $(TARGET)
 
$(TARGET): $(SOURCES) v1_adapter.h $(ROOT)/src/v1.h Makefile
	$(CC) $(CFLAGS) $(SOURCES) $(LDFLAGS) -o $(TARGET)
 
run: $(TARGET)
	./$(TARGET)
 
clean:
	rm -f $(TARGET) benchmark.csv
 
.PHONY: all run clean
 
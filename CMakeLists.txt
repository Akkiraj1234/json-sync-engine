
CC = gcc

TARGET = v1_test
SOURCES = main.c ../third_party/yyjson/src/yyjson.c

CFLAGS = -Wall -Wextra -std=c11 -I../third_party/yyjson/src

all: $(TARGET)

$(TARGET): $(SOURCES) v1.h
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all run clean

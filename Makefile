CC      = gcc
CFLAGS  = -Wall -Wextra -O2
LDFLAGS = -lcrypto

SRCS = object.c tree.c index.c commit.c pes.c util.c
OBJS = object.o tree.o index.o commit.o util.o

%.o: %.c pes.h
	$(CC) $(CFLAGS) -c $< -o $@

pes: pes.o $(OBJS)
	$(CC) -o $@ $^ $(LDFLAGS)

test_objects: test_objects.o object.o util.o
	$(CC) -o $@ $^ $(LDFLAGS)

test_tree: test_tree.o tree.o object.o index.o util.o
	$(CC) -o $@ $^ $(LDFLAGS)

.PHONY: all clean test test-integration

all: pes test_objects test_tree

clean:
	rm -f pes test_objects test_tree *.o
	rm -rf .pes

test: test_objects test_tree
	@echo "=== Running Phase 1 tests ==="
	./test_objects
	@echo ""
	@echo "=== Running Phase 2 tests ==="
	./test_tree

test-integration: pes
	bash test_sequence.sh

CC     = gcc
# -fno-tree-vectorize keeps the "one at a time" AVX2 reference from becoming AVX2 itself
CFLAGS = -O1 -g -Wall -Wextra -fno-tree-vectorize

all: cpuinfo tests

cpuinfo: cpuinfo.c
	$(CC) $(CFLAGS) -o $@ $<

tests: tests.c asm_ops.S
	$(CC) $(CFLAGS) -o $@ tests.c asm_ops.S

check: all
	python3 run.py

clean:
	rm -f cpuinfo tests

.PHONY: all check clean

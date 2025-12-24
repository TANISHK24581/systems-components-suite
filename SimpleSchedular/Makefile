# Makefile for compiling fib, count, hello

# Compiler
CC = gcc
CFLAGS = -Wall -O2

# Executables
EXECS = fib count hello

# Default target
all: $(EXECS)

# Compile fib.c
fib: fib.c
	$(CC) $(CFLAGS) fib.c -o fib

# Compile count.c
count: count.c
	$(CC) $(CFLAGS) count.c -o count

# Compile hello.c
hello: hello.c
	$(CC) $(CFLAGS) hello.c -o hello

# Clean up
clean:
	rm -f $(EXECS)

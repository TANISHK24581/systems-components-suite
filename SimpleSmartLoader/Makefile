
CC = gcc
CFLAGS = -m32 -O2 -Wall -Wextra


NOLIBC_FLAGS = -m32 -nostdlib -nostartfiles -Wl,-Ttext=0x8048000


TARGETS = smartloader fib sum


all: $(TARGETS)


smartloader: smartloader.c
	$(CC) $(CFLAGS) -o $@ smartloader.c


fib: fib.c
	$(CC) $(NOLIBC_FLAGS) -o fib fib.c

sum: sum.c
	$(CC) $(NOLIBC_FLAGS) -o sum sum.c

# Run tests easily
run-fib: smartloader fib
	./smartloader ./fib

run-sum: smartloader sum
	./smartloader ./sum


clean:
	rm -f $(TARGETS)


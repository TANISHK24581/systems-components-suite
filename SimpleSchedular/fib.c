#include <stdio.h>
#include <unistd.h>
#include "dummy_main.h"

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0); // disable buffering

    unsigned long long a = 0, b = 1, c;
    printf("Fib 1: %llu\n", a);
    printf("Fib 2: %llu\n", b);

    for (int i = 3; i <= 100; i++) {
        c = a + b;
        printf("Fib %d: %llu\n", i, c);
        a = b;
        b = c;
        usleep(10000); // small sleep for scheduler visibility
    }
    return 0;
}

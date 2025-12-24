#include <stdio.h>
#include <unistd.h>
#include "dummy_main.h"

int main(int argc, char **argv) {
    // Disable buffering so output appears immediately
    setvbuf(stdout, NULL, _IONBF, 0);

    for (int i = 1; i <= 10; i++) {
        printf("Hello %d\n", i);
        usleep(10000); // small sleep so time slices are visible
    }

    return 0;
}

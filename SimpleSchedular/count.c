#include <stdio.h>
#include <unistd.h>
#include "dummy_main.h"

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0); // Disable buffering

    for (int i = 1; i <= 100; i++) {
        printf("Count: %d\n", i);
        usleep(10000); // small sleep so slices are visible
    }

    return 0;
}

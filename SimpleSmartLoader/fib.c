#define N 30

int __attribute__((aligned(4096))) fib_values[N] = {0};
int result = 0;

int _start() {
    fib_values[0] = 0;
    fib_values[1] = 1;

    for (int i = 2; i < N; i++)
        fib_values[i] = fib_values[i - 1] + fib_values[i - 2];

    for (int i = 0; i < N; i++)
        result += fib_values[i];

    return result;
}


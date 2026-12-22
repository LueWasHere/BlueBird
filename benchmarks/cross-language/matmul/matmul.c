#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

__attribute__((noinline)) static int64_t run_workload(int64_t n) {
    int64_t *a = malloc((size_t)(n * n) * sizeof *a);
    int64_t *b = malloc((size_t)(n * n) * sizeof *b);
    int64_t *c = malloc((size_t)(n * n) * sizeof *c);
    if (!a || !b || !c) exit(2);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            a[i * n + j] = (i * 3 + j * 5 + 1) % 17;
            b[i * n + j] = (i * 7 + j * 11 + 2) % 13;
        }
    }
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            int64_t s = 0;
            for (int64_t k = 0; k < n; ++k) s += a[i * n + k] * b[k * n + j];
            c[i * n + j] = s;
        }
    }
    int64_t total = 0;
    for (int64_t i = 0; i < n * n; ++i) total = (total * 131 + c[i]) % 1000000007;
    free(a); free(b); free(c);
    return total;
}


int main(int argc, char **argv) {
    int64_t n = 48;
    int next = 1;
    if (next < argc && strncmp(argv[next], "--", 2) != 0) {
        n = strtoll(argv[next], NULL, 10);
        next++;
    }
    if (next + 3 < argc && strcmp(argv[next], "--steady") == 0) {
        int64_t warmup = strtoll(argv[next + 1], NULL, 10);
        int64_t reps = strtoll(argv[next + 2], NULL, 10);
        int64_t batch = strtoll(argv[next + 3], NULL, 10);
        volatile int64_t sink = 0;
        int64_t last = 0;
        for (int64_t w = 0; w < warmup; ++w) {
            int64_t t0 = now_ns();
            for (int64_t b = 0; b < batch; ++b) {
                int64_t input = n;
                __asm__ volatile("" : "+r"(input));
                last = run_workload(input);
                __asm__ volatile("" : "+r"(last) : : "memory");
                sink = last;
            }
            int64_t t1 = now_ns();
            fprintf(stderr, "BENCH_WARMUP_NS %lld\n", (long long)(t1 - t0));
        }
        for (int64_t r = 0; r < reps; ++r) {
            int64_t t0 = now_ns();
            for (int64_t b = 0; b < batch; ++b) {
                int64_t input = n;
                __asm__ volatile("" : "+r"(input));
                last = run_workload(input);
                __asm__ volatile("" : "+r"(last) : : "memory");
                sink = last;
            }
            int64_t t1 = now_ns();
            fprintf(stderr, "BENCH_REP_NS %lld\n", (long long)(t1 - t0));
        }
        (void)sink;
        printf("%lld\n", (long long)last);
        return 0;
    }
    printf("%lld\n", (long long)run_workload(n));
    return 0;
}

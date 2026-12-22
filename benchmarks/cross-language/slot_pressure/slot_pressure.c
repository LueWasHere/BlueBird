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

__attribute__((noinline)) static int64_t mix(int64_t seed, int64_t n) {
    int64_t a = seed, b = seed + 1, c = seed + 2, d = seed + 3;
    int64_t e = seed + 4, f = seed + 5, g = seed + 6, h = seed + 7;
    for (int64_t i = 0; i < n; ++i) {
        a = (a * 3 + b) % 1000003;
        b = (b * 5 + c) % 1000003;
        c = (c * 7 + d) % 1000003;
        d = (d * 11 + e) % 1000003;
        e = (e * 13 + f) % 1000003;
        f = (f * 17 + g) % 1000003;
        g = (g * 19 + h) % 1000003;
        h = (h * 23 + a) % 1000003;
    }
    return (a + b + c + d + e + f + g + h) % 1000000007;
}

__attribute__((noinline)) static int64_t run_workload(int64_t n) {
    return mix(12345, n);
}


int main(int argc, char **argv) {
    int64_t n = 100000;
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

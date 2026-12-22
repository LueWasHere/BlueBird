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

typedef struct {
    int64_t len;
    int64_t total;
} Result;

__attribute__((noinline)) static Result run_workload(int64_t n) {
    size_t cap = 32;
    size_t len = 0;
    char *s = malloc(cap);
    if (!s) exit(2);
    for (int64_t i = 0; i < n; ++i) {
        if (len + 3 > cap) {
            cap *= 2;
            char *grown = realloc(s, cap);
            if (!grown) { free(s); exit(2); }
            s = grown;
        }
        s[len++] = '1';
        s[len++] = '2';
    }
    s[len] = '\0';
    int64_t total = 0;
    for (size_t i = 0; i < len; ++i) total += (int64_t)(s[i] - '0');
    Result result = {(int64_t)len, total};
    free(s);
    return result;
}


int main(int argc, char **argv) {
    int64_t n = 20000;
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
        Result last = {0, 0};
        for (int64_t w = 0; w < warmup; ++w) {
            int64_t t0 = now_ns();
            for (int64_t b = 0; b < batch; ++b) {
                int64_t input = n;
                __asm__ volatile("" : "+r"(input));
                last = run_workload(input);
                __asm__ volatile("" : "+r"(last.len), "+r"(last.total) : : "memory");
                sink = last.len ^ last.total;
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
                __asm__ volatile("" : "+r"(last.len), "+r"(last.total) : : "memory");
                sink = last.len ^ last.total;
            }
            int64_t t1 = now_ns();
            fprintf(stderr, "BENCH_REP_NS %lld\n", (long long)(t1 - t0));
        }
        (void)sink;
        printf("%lld %lld\n", (long long)last.len, (long long)last.total);
        return 0;
    }
    Result result = run_workload(n);
    printf("%lld %lld\n", (long long)result.len, (long long)result.total);
    return 0;
}

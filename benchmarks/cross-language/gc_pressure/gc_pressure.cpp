#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

static int64_t now_ns() {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        clock::now().time_since_epoch()).count();
}

__attribute__((noinline)) static int64_t *make_list(int64_t i) {
    return new int64_t[4]{i, i + 1, i + 2, i + 3};
}
__attribute__((noinline)) static void free_list(int64_t *t) {
    delete[] t;
}
__attribute__((noinline)) static int64_t run_workload(int64_t n) {
    int64_t total = 0;
    for (int64_t i = 0; i < n; ++i) {
        int64_t *t = make_list(i);
        total = total + t[0] + t[3];
        free_list(t);
    }
    return total;
}


int main(int argc, char **argv) {
    int64_t n = 300000;
    int next = 1;
    if (next < argc && std::strncmp(argv[next], "--", 2) != 0) {
        n = std::strtoll(argv[next], nullptr, 10);
        next++;
    }
    if (next + 3 < argc && std::strcmp(argv[next], "--steady") == 0) {
        int64_t warmup = std::strtoll(argv[next + 1], nullptr, 10);
        int64_t reps = std::strtoll(argv[next + 2], nullptr, 10);
        int64_t batch = std::strtoll(argv[next + 3], nullptr, 10);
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
            std::cerr << "BENCH_WARMUP_NS " << (now_ns() - t0) << '\n';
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
            std::cerr << "BENCH_REP_NS " << (now_ns() - t0) << '\n';
        }
        (void)sink;
        std::cout << last << '\n';
        return 0;
    }
    std::cout << run_workload(n) << '\n';
    return 0;
}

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

__attribute__((noinline)) static int64_t run_workload(int64_t n) {
    std::vector<int64_t> a, b, c;
    a.reserve(static_cast<size_t>(n * n));
    b.reserve(static_cast<size_t>(n * n));
    c.reserve(static_cast<size_t>(n * n));
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            a.push_back((i * 3 + j * 5 + 1) % 17);
            b.push_back((i * 7 + j * 11 + 2) % 13);
        }
    }
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            int64_t s = 0;
            for (int64_t k = 0; k < n; ++k)
                s += a[static_cast<size_t>(i * n + k)] * b[static_cast<size_t>(k * n + j)];
            c.push_back(s);
        }
    }
    int64_t total = 0;
    for (int64_t v : c) total = (total * 131 + v) % 1000000007;
    return total;
}


int main(int argc, char **argv) {
    int64_t n = 48;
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

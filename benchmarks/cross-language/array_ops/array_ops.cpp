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

__attribute__((noinline)) static int64_t run_workload(int64_t rounds) {
    const int64_t n = 512;
    std::vector<int64_t> base;
    base.reserve(512);
    for (int64_t i = 0; i < n; ++i) base.push_back((i * 7919 + 12345) % 100003);
    std::vector<int64_t> filtered;
    filtered.reserve(512);
    for (int64_t i = 0; i < n; ++i) {
        int64_t v = base[static_cast<size_t>(i)];
        if (v % 2 == 1) filtered.push_back(v);
    }
    std::vector<int64_t> rev;
    rev.reserve(512);
    for (int64_t i = 0; i < n; ++i) rev.push_back(base[static_cast<size_t>(n - 1 - i)]);
    int64_t total = 0;
    for (int64_t r = 0; r < rounds; ++r) {
        int64_t s = 0;
        for (int64_t v : filtered) s += v;
        for (int64_t v : rev) s += v;
        total = (total + s) % 1000000007;
    }
    return total;
}


int main(int argc, char **argv) {
    int64_t n = 800;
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

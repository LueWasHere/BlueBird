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

typedef struct {
    int64_t len;
    int64_t total;
} Result;

__attribute__((noinline)) static Result run_workload(int64_t n) {
    std::string s;
    for (int64_t i = 0; i < n; ++i) s += "12";
    int64_t total = 0;
    for (char c : s) total += static_cast<int64_t>(c - '0');
    return Result{static_cast<int64_t>(s.size()), total};
}


int main(int argc, char **argv) {
    int64_t n = 20000;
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
        Result last{0, 0};
        for (int64_t w = 0; w < warmup; ++w) {
            int64_t t0 = now_ns();
            for (int64_t b = 0; b < batch; ++b) {
                int64_t input = n;
                __asm__ volatile("" : "+r"(input));
                last = run_workload(input);
                __asm__ volatile("" : "+r"(last.len), "+r"(last.total) : : "memory");
                sink = last.len ^ last.total;
            }
            std::cerr << "BENCH_WARMUP_NS " << (now_ns() - t0) << '\n';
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
            std::cerr << "BENCH_REP_NS " << (now_ns() - t0) << '\n';
        }
        (void)sink;
        std::cout << last.len << ' ' << last.total << '\n';
        return 0;
    }
    Result result = run_workload(n);
    std::cout << result.len << ' ' << result.total << '\n';
    return 0;
}

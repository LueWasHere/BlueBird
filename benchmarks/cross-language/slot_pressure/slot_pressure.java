public class slot_pressure {
    static volatile long sink;

    static long runWorkload(long n) {
        return mix(12345, n);
    }

    static long mix(long seed, long n) {
        long a = seed, b = seed + 1, c = seed + 2, d = seed + 3;
        long e = seed + 4, f = seed + 5, g = seed + 6, h = seed + 7;
        for (long i = 0; i < n; i++) {
            a = (a * 3 + b) % 1000003L;
            b = (b * 5 + c) % 1000003L;
            c = (c * 7 + d) % 1000003L;
            d = (d * 11 + e) % 1000003L;
            e = (e * 13 + f) % 1000003L;
            f = (f * 17 + g) % 1000003L;
            g = (g * 19 + h) % 1000003L;
            h = (h * 23 + a) % 1000003L;
        }
        return (a + b + c + d + e + f + g + h) % 1000000007L;
    }

    public static void main(String[] args) {
        long n = 100000;
        int next = 0;
        if (args.length > 0 && !args[0].equals("--steady")) {
            n = Long.parseLong(args[0]);
            next = 1;
        }
        if (next < args.length && args[next].equals("--steady") && next + 3 < args.length) {
            long warmup = Long.parseLong(args[next + 1]);
            long reps = Long.parseLong(args[next + 2]);
            long batch = Long.parseLong(args[next + 3]);
            long last = 0;
            for (long w = 0; w < warmup; w++) {
                long t0 = System.nanoTime();
                for (long b = 0; b < batch; b++) {
                    last = runWorkload(n);
                    sink = last;
                }
                long ns = System.nanoTime() - t0;
                System.err.println("BENCH_WARMUP_NS " + ns);
            }
            for (long r = 0; r < reps; r++) {
                long t0 = System.nanoTime();
                for (long b = 0; b < batch; b++) {
                    last = runWorkload(n);
                    sink = last;
                }
                long ns = System.nanoTime() - t0;
                System.err.println("BENCH_REP_NS " + ns);
            }
            System.out.println(last);
            return;
        }
        System.out.println(runWorkload(n));
    }
}

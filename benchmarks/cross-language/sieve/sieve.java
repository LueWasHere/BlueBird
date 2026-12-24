public class sieve {
    static volatile long sink;

    static long runWorkload(long n) {
        byte[] flags = new byte[(int)(n + 1)];
        for (int i = 0; i <= n; i++) flags[i] = 1;
        for (long i = 2; i * i <= n; i++) {
            if (flags[(int)i] == 1) {
                for (long j = i * i; j <= n; j += i) flags[(int)j] = 0;
            }
        }
        long count = 0;
        for (long i = 2; i <= n; i++) if (flags[(int)i] == 1) count++;
        return count;
    }

    public static void main(String[] args) {
        long n = 5000;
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

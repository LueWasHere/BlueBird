public class array_ops {
    static volatile long sink;

    static long runWorkload(long n) {
        final int size = 512;
        long[] base = new long[size];
        long[] filtered = new long[size];
        long[] rev = new long[size];
        for (int i = 0; i < size; i++) base[i] = (i * 7919L + 12345L) % 100003L;
        int fc = 0;
        for (int i = 0; i < size; i++) {
            long v = base[i];
            if ((v & 1) == 1) filtered[fc++] = v;
        }
        for (int i = 0; i < size; i++) rev[i] = base[size - 1 - i];
        long total = 0;
        for (long r = 0; r < n; r++) {
            long s = 0;
            for (int i = 0; i < fc; i++) s += filtered[i];
            for (int i = 0; i < size; i++) s += rev[i];
            total = (total + s) % 1000000007L;
        }
        return total;
    }

    public static void main(String[] args) {
        long n = 800;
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

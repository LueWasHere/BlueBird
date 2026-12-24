public class matmul {
    static volatile long sink;

    static long runWorkload(long n) {
        int size = (int)n;
        long[] a = new long[size * size];
        long[] b = new long[size * size];
        long[] c = new long[size * size];
        for (int i = 0; i < size; i++) {
            for (int j = 0; j < size; j++) {
                a[i * size + j] = (i * 3L + j * 5L + 1L) % 17L;
                b[i * size + j] = (i * 7L + j * 11L + 2L) % 13L;
            }
        }
        for (int i = 0; i < size; i++) {
            for (int j = 0; j < size; j++) {
                long s = 0;
                for (int k = 0; k < size; k++) s += a[i * size + k] * b[k * size + j];
                c[i * size + j] = s;
            }
        }
        long total = 0;
        for (long v : c) total = (total * 131L + v) % 1000000007L;
        return total;
    }

    public static void main(String[] args) {
        long n = 48;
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

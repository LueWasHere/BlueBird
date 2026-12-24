public class insertion_sort {
    static volatile long sink;

    static long runWorkload(long n) {
        int size = (int)n;
        long[] xs = new long[size];
        for (int i = 0; i < size; i++) xs[i] = (i * 7919L + 12345L) % 100000L;
        for (int i = 1; i < size; i++) {
            long key = xs[i];
            int j = i;
            while (j > 0 && xs[j - 1] > key) {
                xs[j] = xs[j - 1];
                j--;
            }
            xs[j] = key;
        }
        long total = 0;
        for (long v : xs) total = (total * 31L + v) % 1000000007L;
        return total;
    }

    public static void main(String[] args) {
        long n = 768;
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

public class string_build {
    static volatile long sink;

    static long[] runWorkload(long n) {
        StringBuilder sb = new StringBuilder((int)(n * 2));
        for (long i = 0; i < n; i++) sb.append("12");
        String s = sb.toString();
        long total = 0;
        for (int i = 0; i < s.length(); i++) total += s.charAt(i) - '0';
        return new long[] {s.length(), total};
    }

    public static void main(String[] args) {
        long n = 20000;
        int next = 0;
        if (args.length > 0 && !args[0].equals("--steady")) {
            n = Long.parseLong(args[0]);
            next = 1;
        }
        if (next < args.length && args[next].equals("--steady") && next + 3 < args.length) {
            long warmup = Long.parseLong(args[next + 1]);
            long reps = Long.parseLong(args[next + 2]);
            long batch = Long.parseLong(args[next + 3]);
            long[] last = new long[] {0, 0};
            for (long w = 0; w < warmup; w++) {
                long t0 = System.nanoTime();
                for (long b = 0; b < batch; b++) {
                    last = runWorkload(n);
                    sink = last[0] ^ last[1];
                }
                long ns = System.nanoTime() - t0;
                System.err.println("BENCH_WARMUP_NS " + ns);
            }
            for (long r = 0; r < reps; r++) {
                long t0 = System.nanoTime();
                for (long b = 0; b < batch; b++) {
                    last = runWorkload(n);
                    sink = last[0] ^ last[1];
                }
                long ns = System.nanoTime() - t0;
                System.err.println("BENCH_REP_NS " + ns);
            }
            System.out.println(last[0] + " " + last[1]);
            return;
        }
        long[] result = runWorkload(n);
        System.out.println(result[0] + " " + result[1]);
    }
}

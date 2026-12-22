use std::env;
use std::hint::black_box;
use std::time::Instant;

fn parse_args(default: i64) -> (i64, bool, i64, i64, i64) {
    let args: Vec<String> = env::args().skip(1).collect();
    let mut n = default;
    let mut i = 0usize;
    if i < args.len() && !args[i].starts_with("--") {
        if let Ok(v) = args[i].parse::<i64>() {
            n = v;
        }
        i += 1;
    }
    if i + 3 < args.len() && args[i] == "--steady" {
        let w = args[i + 1].parse::<i64>().unwrap_or(0);
        let r = args[i + 2].parse::<i64>().unwrap_or(0);
        let b = args[i + 3].parse::<i64>().unwrap_or(1);
        return (n, true, w, r, b);
    }
    (n, false, 0, 0, 0)
}

#[inline(never)]
fn mix(seed: i64, n: i64) -> i64 {
    let mut a = seed;
    let mut b = seed + 1;
    let mut c = seed + 2;
    let mut d = seed + 3;
    let mut e = seed + 4;
    let mut f = seed + 5;
    let mut g = seed + 6;
    let mut h = seed + 7;
    for _ in 0..n {
        a = (a * 3 + b) % 1000003;
        b = (b * 5 + c) % 1000003;
        c = (c * 7 + d) % 1000003;
        d = (d * 11 + e) % 1000003;
        e = (e * 13 + f) % 1000003;
        f = (f * 17 + g) % 1000003;
        g = (g * 19 + h) % 1000003;
        h = (h * 23 + a) % 1000003;
    }
    (a + b + c + d + e + f + g + h) % 1000000007
}

#[inline(never)]
fn run_workload(n: i64) -> i64 {
    mix(12345, n)
}


fn main() {
    let (n, steady, warmup, reps, batch) = parse_args(100000);
    if !steady {
        println!("{}", run_workload(n));
        return;
    }
    let mut last: i64 = 0;
    for _ in 0..warmup {
        let t0 = Instant::now();
        for _ in 0..batch {
            let input = black_box(n);
            last = run_workload(input);
            last = black_box(last);
        }
        eprintln!("BENCH_WARMUP_NS {}", t0.elapsed().as_nanos());
    }
    for _ in 0..reps {
        let t0 = Instant::now();
        for _ in 0..batch {
            let input = black_box(n);
            last = run_workload(input);
            last = black_box(last);
        }
        eprintln!("BENCH_REP_NS {}", t0.elapsed().as_nanos());
    }
    println!("{}", last);
}

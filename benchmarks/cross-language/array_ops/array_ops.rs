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
fn run_workload(rounds: i64) -> i64 {
    let n: i64 = 512;
    let mut base: Vec<i64> = Vec::new();
    base.reserve(512);
    for i in 0..n {
        base.push((i * 7919 + 12345) % 100003);
    }
    let mut filtered: Vec<i64> = Vec::new();
    filtered.reserve(512);
    for i in 0..n {
        let v = base[i as usize];
        if v % 2 == 1 {
            filtered.push(v);
        }
    }
    let mut rev: Vec<i64> = Vec::new();
    rev.reserve(512);
    for i in 0..n {
        rev.push(base[(n - 1 - i) as usize]);
    }
    let mut total: i64 = 0;
    for _ in 0..rounds {
        let mut s: i64 = 0;
        for v in &filtered {
            s += *v;
        }
        for v in &rev {
            s += *v;
        }
        total = (total + s) % 1000000007;
    }
    total
}


fn main() {
    let (n, steady, warmup, reps, batch) = parse_args(800);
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

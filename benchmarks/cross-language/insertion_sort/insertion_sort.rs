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
fn run_workload(n: i64) -> i64 {
    let mut xs: Vec<i64> = (0..n)
        .map(|i| (i * 7919 + 12345) % 100000)
        .collect();
    let mut i: i64 = 1;
    while i < n {
        let key = xs[i as usize];
        let mut j = i;
        while j > 0 && xs[(j - 1) as usize] > key {
            xs[j as usize] = xs[(j - 1) as usize];
            j -= 1;
        }
        xs[j as usize] = key;
        i += 1;
    }
    let mut total: i64 = 0;
    for v in xs {
        total = (total * 31 + v) % 1000000007;
    }
    total
}


fn main() {
    let (n, steady, warmup, reps, batch) = parse_args(768);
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

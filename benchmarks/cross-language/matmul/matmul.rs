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
    let mut a: Vec<i64> = Vec::new();
    let mut b: Vec<i64> = Vec::new();
    let mut c: Vec<i64> = Vec::new();
    a.reserve((n * n) as usize);
    b.reserve((n * n) as usize);
    c.reserve((n * n) as usize);
    for i in 0..n {
        for j in 0..n {
            a.push((i * 3 + j * 5 + 1) % 17);
            b.push((i * 7 + j * 11 + 2) % 13);
        }
    }
    for i in 0..n {
        for j in 0..n {
            let mut s: i64 = 0;
            for k in 0..n {
                s += a[(i * n + k) as usize] * b[(k * n + j) as usize];
            }
            c.push(s);
        }
    }
    let mut total: i64 = 0;
    for v in c {
        total = (total * 131 + v) % 1000000007;
    }
    total
}


fn main() {
    let (n, steady, warmup, reps, batch) = parse_args(48);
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

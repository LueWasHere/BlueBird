fn fib_naive( nth: Uint8 ) -> Uint64 | !ValueError {
    guard ( nth > 93 ) { panic ValueError("Fibonacci overflow beyond 93rd term."); }

    if (nth == 0) { return 0; }

    mut a: Uint64 = 0;
    mut b: Uint64 = 1;

    for ( i: int64 in 1..nth ) {
        a, b = b, a + b;
    }

    return b;
}

fn fib_rec( nth: Uint8 ) -> Uint64 | !ValueError {
    ###
    Recursive function to calculate the nth Fibonacci number.
    ###
    
    if ( nth > 93 ) { throw ValueError( "Computing past 93rd Fibonacci number will result in a number greater than the unsigned 64-bit integer limit." ); }

    if (nth == 0) { return 0; }
    elif (nth == 1) { return 1; }
    else { return fib_rec(nth - 1) + fib_rec(nth - 2); }
}

fn fib_naive( nth: Uint8 ) -> Uint64 | !ValueError {
    ###
    Naive loop-based function to calculate the nth Fibonacci number.
    ###

    guard ( nth > 93 ) { panic ValueError( "Computing past 93rd Fibonacci number will result in a number greater than the unsigned 64-bit integer limit." ); }

    if (nth == 0) { return 0; }

    mut a: Uint64 = 0;
    mut b: Uint64 = 1;

    for ( i: Uint64 in 1..nth ) {
        if (a < b) { a = a + b; }
        else { b = a + b; }
    }

    return a if (a > b) else b; # Alot like python, perenthesis also not necessary (included for readability)
}

fn fib_idiomatic(nth: Uint8) -> Uint64 | !ValueError
    guard nth <= 93 else
        panic ValueError("nth > 93 overflows Uint64")

    if nth == 0 { return 0 }

    mut a: Uint64 = 0
    mut b: Uint64 = 1

    for _ in 1..nth
        a, b = b, a + b

    return b

# Keep exponential recursion small. Both loop versions handle large inputs.
print(fib_rec(10));
print(fib_naive(92));
print(fib_idiomatic(92));

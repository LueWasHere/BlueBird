package main

import (
	"fmt"
	"os"
	"strconv"
	"strings"
	"time"
)

var sink int64

func parseArgs(def int64) (int64, bool, int64, int64, int64) {
	n := def
	i := 1
	if i < len(os.Args) && !strings.HasPrefix(os.Args[i], "--") {
		if v, err := strconv.ParseInt(os.Args[i], 10, 64); err == nil {
			n = v
		}
		i++
	}
	if i+3 < len(os.Args) && os.Args[i] == "--steady" {
		w, _ := strconv.ParseInt(os.Args[i+1], 10, 64)
		r, _ := strconv.ParseInt(os.Args[i+2], 10, 64)
		b, _ := strconv.ParseInt(os.Args[i+3], 10, 64)
		return n, true, w, r, b
	}
	return n, false, 0, 0, 0
}

//go:noinline
func mix(seed, n int64) int64 {
	a := seed
	b := seed + 1
	c := seed + 2
	d := seed + 3
	e := seed + 4
	f := seed + 5
	g := seed + 6
	h := seed + 7
	for i := int64(0); i < n; i++ {
		a = (a*3 + b) % 1000003
		b = (b*5 + c) % 1000003
		c = (c*7 + d) % 1000003
		d = (d*11 + e) % 1000003
		e = (e*13 + f) % 1000003
		f = (f*17 + g) % 1000003
		g = (g*19 + h) % 1000003
		h = (h*23 + a) % 1000003
	}
	return (a + b + c + d + e + f + g + h) % 1000000007
}

func runWorkload(n int64) int64 {
	return mix(12345, n)
}

func main() {
	n, steady, warmup, reps, batch := parseArgs(100000)
	if !steady {
		fmt.Println(runWorkload(n))
		return
	}
	var last int64
	for w := int64(0); w < warmup; w++ {
		t0 := time.Now()
		for b := int64(0); b < batch; b++ {
			last = runWorkload(n)
			sink = last
		}
		fmt.Fprintf(os.Stderr, "BENCH_WARMUP_NS %d\n", time.Since(t0).Nanoseconds())
	}
	for r := int64(0); r < reps; r++ {
		t0 := time.Now()
		for b := int64(0); b < batch; b++ {
			last = runWorkload(n)
			sink = last
		}
		fmt.Fprintf(os.Stderr, "BENCH_REP_NS %d\n", time.Since(t0).Nanoseconds())
	}
	fmt.Println(last)
	_ = sink
}

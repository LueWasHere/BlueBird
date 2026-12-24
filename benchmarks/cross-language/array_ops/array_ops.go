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

func runWorkload(rounds int64) int64 {
	const n = int64(512)
	base := make([]int64, n)
	filtered := make([]int64, 0, n)
	rev := make([]int64, n)
	for i := int64(0); i < n; i++ {
		base[i] = (i*7919 + 12345) % 100003
	}
	for i := int64(0); i < n; i++ {
		v := base[i]
		if v%2 == 1 {
			filtered = append(filtered, v)
		}
	}
	for i := int64(0); i < n; i++ {
		rev[i] = base[n-1-i]
	}
	total := int64(0)
	for r := int64(0); r < rounds; r++ {
		s := int64(0)
		for _, v := range filtered {
			s += v
		}
		for _, v := range rev {
			s += v
		}
		total = (total + s) % 1000000007
	}
	return total
}

func main() {
	n, steady, warmup, reps, batch := parseArgs(800)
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

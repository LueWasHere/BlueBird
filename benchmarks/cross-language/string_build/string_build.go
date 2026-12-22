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

// uses strings.Builder
func runWorkload(n int64) (int64, int64) {
	var b strings.Builder
	b.Grow(int(n) * 2)
	for i := int64(0); i < n; i++ {
		b.WriteString("12")
	}
	s := b.String()
	total := int64(0)
	for i := 0; i < len(s); i++ {
		total += int64(s[i] - '0')
	}
	return int64(len(s)), total
}

func main() {
	n, steady, warmup, reps, batch := parseArgs(20000)
	if !steady {
		ln, total := runWorkload(n)
		fmt.Println(ln, total)
		return
	}
	var lastLen, lastTotal int64
	for w := int64(0); w < warmup; w++ {
		t0 := time.Now()
		for b := int64(0); b < batch; b++ {
			lastLen, lastTotal = runWorkload(n)
			sink = lastLen ^ lastTotal
		}
		fmt.Fprintf(os.Stderr, "BENCH_WARMUP_NS %d\n", time.Since(t0).Nanoseconds())
	}
	for r := int64(0); r < reps; r++ {
		t0 := time.Now()
		for b := int64(0); b < batch; b++ {
			lastLen, lastTotal = runWorkload(n)
			sink = lastLen ^ lastTotal
		}
		fmt.Fprintf(os.Stderr, "BENCH_REP_NS %d\n", time.Since(t0).Nanoseconds())
	}
	fmt.Println(lastLen, lastTotal)
	_ = sink
}

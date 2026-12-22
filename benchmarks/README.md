# Fibonacci smoke workload

Run `make clean && make && sh tools/measure.sh` on Linux.
The expected result is 2971215073. Each sample includes process startup,
source parsing, compilation, execution and output. This tiny workload
primarily measures startup. Do not use it to rank language runtimes.
Record the commit, CPU, OS, compiler, flags and raw samples with any results.

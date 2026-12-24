const N = process.argv.length > 2 ? Number(process.argv[2]) : 26;
function fib(n) {
  if (n < 2) return n;
  return fib(n - 1) + fib(n - 2);
}
console.log(fib(N));

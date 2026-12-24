const N = process.argv.length > 2 ? Number(process.argv[2]) : 500000;
let x = 12345;
let total = 0;
for (let i = 0; i < N; i++) {
  x = (x * 48271) % 2147483647;
  total = (total + x) % 1000000007;
}
console.log(total);

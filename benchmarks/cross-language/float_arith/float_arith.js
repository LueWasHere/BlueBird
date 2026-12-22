const N = process.argv.length > 2 ? Number(process.argv[2]) : 200000;
let x = 1.0;
let total = 0.0;
for (let i = 0; i < N; i++) {
  x = (x * 1.000001 + 0.5) / 1.000001;
  total += x / (i + 1);
}
console.log(Math.trunc(total * 1000.0));

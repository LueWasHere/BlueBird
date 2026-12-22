const N = process.argv.length > 2 ? Number(process.argv[2]) : 48;
const a = [];
const b = [];
for (let i = 0; i < N; i++) {
  for (let j = 0; j < N; j++) {
    a.push((i * 3 + j * 5 + 1) % 17);
    b.push((i * 7 + j * 11 + 2) % 13);
  }
}
const c = [];
for (let i = 0; i < N; i++) {
  for (let j = 0; j < N; j++) {
    let s = 0;
    for (let k = 0; k < N; k++) s += a[i * N + k] * b[k * N + j];
    c.push(s);
  }
}
let total = 0;
for (const v of c) total = (total * 131 + v) % 1000000007;
console.log(total);

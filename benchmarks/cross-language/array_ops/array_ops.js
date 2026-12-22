const ROUNDS = process.argv.length > 2 ? Number(process.argv[2]) : 800;
const n = 512;
const base = [];
for (let i = 0; i < n; i++) base.push((i * 7919 + 12345) % 100003);
const filtered = [];
for (let i = 0; i < n; i++) {
  const v = base[i];
  if (v % 2 === 1) filtered.push(v);
}
const rev = [];
for (let i = 0; i < n; i++) rev.push(base[n - 1 - i]);
let total = 0;
for (let r = 0; r < ROUNDS; r++) {
  let s = 0;
  for (const v of filtered) s += v;
  for (const v of rev) s += v;
  total = (total + s) % 1000000007;
}
console.log(total);

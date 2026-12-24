const N = process.argv.length > 2 ? Number(process.argv[2]) : 768;
const xs = [];
for (let i = 0; i < N; i++) xs.push((i * 7919 + 12345) % 100000);
let i = 1;
while (i < N) {
  const key = xs[i];
  let j = i;
  while (j > 0 && xs[j - 1] > key) {
    xs[j] = xs[j - 1];
    j -= 1;
  }
  xs[j] = key;
  i += 1;
}
let total = 0;
for (const v of xs) total = (total * 31 + v) % 1000000007;
console.log(total);

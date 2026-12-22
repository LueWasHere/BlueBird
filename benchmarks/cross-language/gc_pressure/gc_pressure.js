const N = process.argv.length > 2 ? Number(process.argv[2]) : 300000;
let total = 0;
for (let i = 0; i < N; i++) {
  const t = [i, i + 1, i + 2, i + 3];
  total = total + t[0] + t[3];
}
console.log(total);

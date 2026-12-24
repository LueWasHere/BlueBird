const N = process.argv.length > 2 ? Number(process.argv[2]) : 5000;
const flags = [];
for (let i = 0; i <= N; i++) flags.push(1);
for (let i = 2; i * i <= N; i++) {
  if (flags[i] === 1) {
    for (let j = i * i; j <= N; j += i) flags[j] = 0;
  }
}
let count = 0;
for (let i = 2; i <= N; i++) if (flags[i] === 1) count++;
console.log(count);

const N = process.argv.length > 2 ? Number(process.argv[2]) : 600;
let total = 0;
for (let i = 0; i < N; i++) {
  for (let j = 0; j < N; j++) total = total + (i * j) % 7;
}
console.log(total);

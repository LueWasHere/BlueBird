const N = process.argv.length > 2 ? Number(process.argv[2]) : 200000;
let total = 0;
for (let i = 0; i < N; i++) {
  const p = { x: i, y: i + 1 };
  total = total + p.x + p.y;
}
console.log(total);

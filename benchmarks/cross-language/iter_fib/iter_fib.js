const REPS = process.argv.length > 2 ? Number(process.argv[2]) : 20000;
let total = 0;
for (let r = 0; r < REPS; r++) {
  let a = 0;
  let b = 1;
  for (let i = 0; i < 47; i++) {
    const next = a + b;
    a = b;
    b = next;
  }
  total = (total + a) % 1000000007;
}
console.log(total);

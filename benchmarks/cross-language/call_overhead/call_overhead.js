const N = process.argv.length > 2 ? Number(process.argv[2]) : 500000;
function add(a, b) {
  return a + b;
}
let total = 0;
for (let i = 0; i < N; i++) total = add(total, i % 13);
console.log(total);

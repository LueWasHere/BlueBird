const N = process.argv.length > 2 ? Number(process.argv[2]) : 100000;
function mix(seed, n) {
  let a = seed;
  let b = seed + 1;
  let c = seed + 2;
  let d = seed + 3;
  let e = seed + 4;
  let f = seed + 5;
  let g = seed + 6;
  let h = seed + 7;
  for (let i = 0; i < n; i++) {
    a = (a * 3 + b) % 1000003;
    b = (b * 5 + c) % 1000003;
    c = (c * 7 + d) % 1000003;
    d = (d * 11 + e) % 1000003;
    e = (e * 13 + f) % 1000003;
    f = (f * 17 + g) % 1000003;
    g = (g * 19 + h) % 1000003;
    h = (h * 23 + a) % 1000003;
  }
  return (a + b + c + d + e + f + g + h) % 1000000007;
}
console.log(mix(12345, N));

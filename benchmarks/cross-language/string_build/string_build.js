const N = process.argv.length > 2 ? Number(process.argv[2]) : 20000;
let s = "";
for (let i = 0; i < N; i++) s += "12";
let total = 0;
for (let i = 0; i < s.length; i++) total += s.charCodeAt(i) - 48;
console.log(s.length, total);

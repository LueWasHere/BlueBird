// Shared in-process steady-state wrapper for Node.js.
// Usage: node steady.js workload.js SIZE WARMUP REPS BATCH
'use strict';

const fs = require('fs');
const [script, sizeArg, warmupArg, repsArg, batchArg] = process.argv.slice(2);
const source = fs.readFileSync(script, 'utf8');
const warmup = Number(warmupArg);
const reps = Number(repsArg);
const batch = Number(batchArg);

const fn = new Function('process', 'console', source);
const fakeProcess = {
  argv: sizeArg === undefined || sizeArg === '-'
    ? ['node', script]
    : ['node', script, sizeArg],
};
let captured = '';
const fakeConsole = {
  log(...args) {
    captured = args.map((x) => String(x)).join(' ');
  },
};

function invoke() {
  captured = '';
  fn(fakeProcess, fakeConsole);
}

function nowNs() {
  return process.hrtime.bigint();
}

for (let w = 0; w < warmup; w++) {
  const t0 = nowNs();
  for (let b = 0; b < batch; b++) invoke();
  const t1 = nowNs();
  process.stderr.write(`BENCH_WARMUP_NS ${t1 - t0}\n`);
}

for (let r = 0; r < reps; r++) {
  const t0 = nowNs();
  for (let b = 0; b < batch; b++) invoke();
  const t1 = nowNs();
  process.stderr.write(`BENCH_REP_NS ${t1 - t0}\n`);
}

process.stdout.write(captured + '\n');

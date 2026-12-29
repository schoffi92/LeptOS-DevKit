// jit.js - does V8's JIT work here? For d8 and for Node:
//
//   d8 --allow-natives-syntax --expose-gc jit.js
//   node --allow-natives-syntax --expose-gc jit.js
//
// Prints "ok NAME" or "FAIL NAME: why" for each, how long a number loop
// takes, and "N failed". With --jitless, "code is compiled" fails: so it
// can tell.
const say = typeof print === 'function' ? print : console.log;
let failed = 0;
function check(name, fn) {
  try {
    fn();
    say('ok ' + name);
  } catch (e) {
    failed++;
    say('FAIL ' + name + ': ' + (e && e.stack || e));
  }
}
function same(a, b) {
  if (a !== b) throw new Error(`${a}, not ${b}`);
}
function optimize(f, ...args) {
  %PrepareFunctionForOptimization(f);
  f(...args); f(...args);
  %OptimizeFunctionOnNextCall(f);
  return f(...args);
}
const optimized = (f) => (%GetOptimizationStatus(f) & 16) !== 0;

check('code is compiled', () => {
  function add(a, b) { return a + b; }
  same(optimize(add, 20, 22), 42);
  same(optimized(add), true);
});

check('wrong guesses go back to the interpreter', () => {
  function add(a, b) { return a + b; }
  optimize(add, 1, 2);
  same(add('a', 1), 'a1');
  same(optimized(add), false);
  same(optimize(add, 'x', 'y'), 'xy');
  same(add(1n, 2n), 3n);
});

check('a hot loop compiles by itself', () => {
  function sum(n) { let s = 0; for (let i = 0; i < n; i++) s = (s + i * i) % 1000003; return s; }
  let r;
  for (let i = 0; i < 40; i++) r = sum(200000);
  let slow = 0n;
  for (let i = 0n; i < 200000n; i++) slow = (slow + i * i) % 1000003n;
  same(BigInt(r), slow);
});

check('exceptions through compiled code', () => {
  function thrower(x) { if (x > 2) throw new RangeError('x' + x); return x; }
  function catcher(x) { try { return thrower(x); } catch (e) { return e.message; } finally { x = 0; } }
  %PrepareFunctionForOptimization(thrower);
  same(optimize(catcher, 1), 1);
  same(catcher(3), 'x3');
  const deep = (n) => deep(n + 1);
  let name;
  try { deep(0); } catch (e) { name = e.name; }
  same(name, 'RangeError');
});

check('regular expressions, compiled', () => {
  const text = 'key42=value7;'.repeat(3000);
  for (let i = 0; i < 5; i++) {
    same(text.match(/(\w+?)(\d+)=(\w+);/g).length, 3000);
    same(text.replace(/\d+/g, (d) => d * 2).slice(0, 14), 'key84=value14;');
  }
  same(/(?<=a)b{2,}$/u.test('xabbb'), true);
});

check('garbage collection while compiled code runs', () => {
  function build(n) { const a = []; for (let i = 0; i < n; i++) a.push({ i, s: 's' + i, f: () => i }); return a; }
  let total = 0;
  for (let k = 0; k < 30; k++) {
    const a = build(20000);
    if (k % 5 === 0) gc();
    for (const o of a) total += o.f() + o.s.length;
  }
  same(total, 30 * (199990000 + 108890));  // the numbers, and the lengths of their names
});

check('more code than fits: old code goes, new code comes', () => {
  // Each function is new source, so each has code of its own.
  let bad = 0;
  for (let i = 0; i < 1500; i++) {
    let body = 'let s = x;';
    for (let j = 0; j < 40; j++) body += `s = (s * ${j + 3} + o.a${j % 7} + ${i}) % 65521;`;
    const f = new Function('x', 'o', body + 'return s;');
    const o = { a0: 1, a1: 2, a2: 3, a3: 4, a4: 5, a5: 6, a6: i };
    const plain = f(5, o);
    if (optimize(f, 5, o) !== plain) bad++;
  }
  same(bad, 0);
});

{
  function loop(n) { let x = 1, s = 0; for (let i = 0; i < n; i++) { x = (x * 48271) % 2147483647; s += x & 7; } return s; }
  const t = Date.now();
  const r = loop(2e7);
  say(`20 million rounds: ${Date.now() - t} ms (${r})`);
}
say(`${failed} failed`);

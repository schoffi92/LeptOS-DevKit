// checks.js - what node.lapp's node must do, run by run_host_tests.sh on a
// Linux build with LeptOS's code paths (or on LeptOS itself):
//
//   node checks.js [fixtures] [--on-leptos]
//
// fixtures: Node's test/fixtures (for its TLS keys). --on-leptos: on LeptOS
// itself, where there is no AF_UNIX (on Linux with LeptOS's paths there
// is). LEPTOS_PATHS=1 in the environment: LeptOS's libuv (no fs.watch, no
// IPC pipes).
//
// Prints "ok <name>" or "FAIL <name>: why" for each, then a count; exits 1
// if any failed.
'use strict';

const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const net = require('net');
const http = require('http');
const dgram = require('dgram');
const zlib = require('zlib');
const crypto = require('crypto');
const cp = require('child_process');
const { Worker } = require('worker_threads');

const ON_LEPTOS = process.argv.includes('--on-leptos');
const FIXTURES = process.argv.slice(2).find((a) => !a.startsWith('--')) || '';
const TMP = fs.mkdtempSync(path.join(os.tmpdir(), 'node-checks-'));
const checks = [];
const check = (name, fn) => checks.push([name, fn]);

// A promise that gives up after ms, so a hang is a failure, not a stop.
function within(ms, p) {
  let t;
  return Promise.race([
    p,
    new Promise((_, no) => { t = setTimeout(() => no(new Error(`no answer in ${ms} ms`)), ms); }),
  ]).finally(() => clearTimeout(t));
}

check('versions', () => {
  assert.strictEqual(process.version, 'v16.20.2');
  assert.match(process.versions.v8, /^9\.4\./);
  assert.match(process.versions.uv, /^1\.53\./);
  assert.ok(process.versions.openssl);
});

check('no WebAssembly, no Intl', () => {
  assert.strictEqual(typeof WebAssembly, 'undefined');
  assert.strictEqual(typeof Intl, 'undefined');
  // Without ICU, normalize() gives the string as it is.
  assert.strictEqual('a\u0308'.normalize('NFC'), 'a\u0308');
});

check('the JIT compiles', () => {
  require('v8').setFlagsFromString('--allow-natives-syntax');
  const [r, status] = new Function(`
    function add(a, b) { return a + b; }
    %PrepareFunctionForOptimization(add);
    add(1, 2); add(3, 4);
    %OptimizeFunctionOnNextCall(add);
    return [add(20, 22), %GetOptimizationStatus(add)];`)();
  require('v8').setFlagsFromString('--no-allow-natives-syntax');
  assert.strictEqual(r, 42);
  assert.ok(status & 16, `status ${status}`);
});

check('language: classes, generators, async, BigInt, regexps', async () => {
  class A { #x = 2; get x() { return this.#x; } }
  function* g() { yield 1; yield 2; }
  assert.strictEqual(new A().x + [...g()].reduce((a, b) => a + b), 5);
  assert.strictEqual(await Promise.all([1, Promise.resolve(2)]).then((v) => v[1]), 2);
  assert.strictEqual(2n ** 64n, 18446744073709551616n);
  assert.deepStrictEqual({ ...'2026-12-25'.match(/(?<y>\d+)-(?<m>\d+)/).groups }, { y: '2026', m: '12' });
  assert.strictEqual('ä€😀'.length, 4);
});

check('deep recursion: main thread', () => {
  const f = (n) => (n ? f(n - 1) + 1 : 0);
  assert.strictEqual(f(8000), 8000);
  assert.throws(() => { const g = () => g(); g(); }, RangeError);
});

check('deep recursion: a worker', () => within(10000, new Promise((ok, no) => {
  const w = new Worker(`
    const f = (n) => (n ? f(n - 1) + 1 : 0);
    let over = false;
    try { const g = () => g(); g(); } catch (e) { over = e instanceof RangeError; }
    require('worker_threads').parentPort.postMessage([f(5000), over]);`, { eval: true });
  w.on('message', (m) => { try { assert.deepStrictEqual(m, [5000, true]); ok(); } catch (e) { no(e); } });
  w.on('error', no);
})));

// Two at once: node holds 17 of LeptOS's 32 descriptors from the start
// (libuv's wake-up pipes, stdio), and a worker takes 4 or 5 more.
check('workers: messages and SharedArrayBuffer', () => within(10000, new Promise((ok, no) => {
  const sab = new SharedArrayBuffer(4 * 4);
  const n = new Int32Array(sab);
  let done = 0;
  for (let i = 0; i < 2; i++) {
    const w = new Worker(`
      const { workerData: [sab, i], parentPort } = require('worker_threads');
      const n = new Int32Array(sab);
      for (let k = 0; k < 10000; k++) Atomics.add(n, 0, 1);
      parentPort.postMessage(i);`, { eval: true, workerData: [sab, i] });
    w.on('error', no);
    w.on('exit', () => {
      if (++done === 2) {
        try { assert.strictEqual(Atomics.load(n, 0), 20000); ok(); } catch (e) { no(e); }
      }
    });
  }
})));

check('fs: files, folders, streams, promises', async () => {
  const d = path.join(TMP, 'fs');
  fs.mkdirSync(path.join(d, 'a', 'b'), { recursive: true });
  fs.writeFileSync(path.join(d, 'a', 'x.txt'), 'hello\n');
  fs.appendFileSync(path.join(d, 'a', 'x.txt'), 'world\n');
  fs.renameSync(path.join(d, 'a', 'x.txt'), path.join(d, 'a', 'b', 'y.txt'));
  assert.strictEqual(fs.readFileSync(path.join(d, 'a', 'b', 'y.txt'), 'utf8'), 'hello\nworld\n');
  assert.deepStrictEqual(fs.readdirSync(path.join(d, 'a'), { withFileTypes: true })
    .map((e) => [e.name, e.isDirectory()]), [['b', true]]);
  const st = await fs.promises.stat(path.join(d, 'a', 'b', 'y.txt'));
  assert.strictEqual(st.size, 12);
  await new Promise((ok, no) => {
    fs.createReadStream(path.join(d, 'a', 'b', 'y.txt'))
      .pipe(zlib.createGzip())
      .pipe(fs.createWriteStream(path.join(d, 'y.gz')))
      .on('finish', ok).on('error', no);
  });
  assert.strictEqual(zlib.gunzipSync(fs.readFileSync(path.join(d, 'y.gz'))).toString(), 'hello\nworld\n');
  fs.copyFileSync(path.join(d, 'y.gz'), path.join(d, 'z.gz'));
  fs.symlinkSync('y.gz', path.join(d, 'link'));
  assert.ok(fs.lstatSync(path.join(d, 'link')).isSymbolicLink());
  fs.rmSync(d, { recursive: true });
  assert.ok(!fs.existsSync(d));
});

check('fs.watch is not there, fs.watchFile is', async () => {
  const f = path.join(TMP, 'watched');
  fs.writeFileSync(f, '1');
  // LeptOS has no file system events (libuv's uv_fs_event gives ENOSYS).
  let watchErr = null;
  try { fs.watch(f).close(); } catch (e) { watchErr = e; }
  if (process.env.LEPTOS_PATHS) assert.ok(watchErr && /ENOSYS/.test(watchErr.code + watchErr.message));
  await within(10000, new Promise((ok) => {
    fs.watchFile(f, { interval: 50 }, () => { fs.unwatchFile(f); ok(); });
    setTimeout(() => fs.writeFileSync(f, '22'), 200);
  }));
});

check('zlib: gzip, deflate, brotli', () => {
  const data = Buffer.from('LeptOS '.repeat(1000));
  assert.ok(zlib.gunzipSync(zlib.gzipSync(data)).equals(data));
  assert.ok(zlib.inflateRawSync(zlib.deflateRawSync(data)).equals(data));
  assert.ok(zlib.brotliDecompressSync(zlib.brotliCompressSync(data)).equals(data));
});

check('crypto: hashes, HMAC, KDFs, ciphers, keys', async () => {
  assert.strictEqual(crypto.createHash('sha256').update('abc').digest('hex'),
    'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad');
  assert.strictEqual(crypto.createHmac('sha1', 'k').update('d').digest('hex').length, 40);
  assert.strictEqual(crypto.pbkdf2Sync('pw', 'salt', 1000, 32, 'sha256').length, 32);
  assert.strictEqual(crypto.scryptSync('pw', 'salt', 32).length, 32);
  assert.strictEqual(crypto.randomBytes(64).length, 64);
  const key = crypto.randomBytes(32), iv = crypto.randomBytes(12);
  const c = crypto.createCipheriv('aes-256-gcm', key, iv);
  const enc = Buffer.concat([c.update('secret'), c.final()]);
  const d = crypto.createDecipheriv('aes-256-gcm', key, iv);
  d.setAuthTag(c.getAuthTag());
  assert.strictEqual(Buffer.concat([d.update(enc), d.final()]).toString(), 'secret');
  const { publicKey, privateKey } = crypto.generateKeyPairSync('ed25519');
  const sig = crypto.sign(null, Buffer.from('m'), privateKey);
  assert.ok(crypto.verify(null, Buffer.from('m'), publicKey, sig));
  const h = await crypto.webcrypto.subtle.digest('SHA-256', Buffer.from('abc'));
  assert.strictEqual(Buffer.from(h).toString('hex').slice(0, 8), 'ba7816bf');
});

check('net: TCP on 127.0.0.1', () => within(10000, new Promise((ok, no) => {
  const srv = net.createServer((s) => s.pipe(s)).listen(0, '127.0.0.1', () => {
    const c = net.connect(srv.address().port, '127.0.0.1', () => c.end('ping'));
    let got = '';
    c.on('data', (b) => { got += b; });
    c.on('end', () => { srv.close(); try { assert.strictEqual(got, 'ping'); ok(); } catch (e) { no(e); } });
    c.on('error', no);
  });
})));

check('net: no Unix-domain sockets', () => within(10000, new Promise((ok, no) => {
  if (!ON_LEPTOS) return ok();
  const srv = net.createServer();
  srv.on('error', () => ok());
  srv.listen(path.join(TMP, 'sock'), () => { srv.close(); no(new Error('listened on a Unix socket')); });
})));

check('http: server and client', () => within(10000, new Promise((ok, no) => {
  const srv = http.createServer((q, r) => r.end(`hi ${q.url}`)).listen(0, '127.0.0.1', () => {
    http.get(`http://127.0.0.1:${srv.address().port}/x`, (r) => {
      let b = '';
      r.on('data', (d) => { b += d; });
      r.on('end', () => { srv.close(); try { assert.strictEqual(b, 'hi /x'); ok(); } catch (e) { no(e); } });
    }).on('error', no);
  });
})));

check('https: TLS server and client', () => within(15000, new Promise((ok, no) => {
  const k = path.join(FIXTURES, 'keys');
  if (!FIXTURES || !fs.existsSync(path.join(k, 'agent1-key.pem'))) return ok();
  const https = require('https');
  const opts = { key: fs.readFileSync(path.join(k, 'agent1-key.pem')),
                 cert: fs.readFileSync(path.join(k, 'agent1-cert.pem')) };
  const srv = https.createServer(opts, (q, r) => r.end('secure')).listen(0, '127.0.0.1', () => {
    https.get({ host: '127.0.0.1', port: srv.address().port, path: '/',
                ca: fs.readFileSync(path.join(k, 'ca1-cert.pem')), servername: 'agent1' }, (r) => {
      let b = '';
      r.on('data', (d) => { b += d; });
      r.on('end', () => {
        srv.close();
        try { assert.strictEqual(b, 'secure'); assert.ok(r.socket.getProtocol()); ok(); } catch (e) { no(e); }
      });
    }).on('error', (e) => { srv.close(); no(e); });
  });
})));

check('dgram: UDP on 127.0.0.1', () => within(10000, new Promise((ok, no) => {
  const a = dgram.createSocket('udp4'), b = dgram.createSocket('udp4');
  b.on('message', (m) => { a.close(); b.close(); try { assert.strictEqual(m.toString(), 'u'); ok(); } catch (e) { no(e); } });
  b.bind(0, '127.0.0.1', () => a.send('u', b.address().port, '127.0.0.1'));
})));

check('dns.lookup: localhost', () => within(10000, require('dns').promises.lookup('localhost', 4)
  .then((r) => assert.strictEqual(r.address, '127.0.0.1'))));

check('child_process: spawnSync, exec, pipes, exit codes', async () => {
  const r = cp.spawnSync('/bin/sh', ['-c', 'echo out; echo err >&2; exit 3']);
  assert.strictEqual(r.stdout.toString(), 'out\n');
  assert.strictEqual(r.stderr.toString(), 'err\n');
  assert.strictEqual(r.status, 3);
  const { stdout } = await require('util').promisify(cp.exec)('echo $((6*7))');
  assert.strictEqual(stdout, '42\n');
  await within(10000, new Promise((ok, no) => {
    const c = cp.spawn(process.execPath, ['-e', 'process.stdin.pipe(process.stdout)']);
    let got = '';
    c.stdout.on('data', (d) => { got += d; });
    c.on('close', (code) => { try { assert.strictEqual(got, 'round trip'); assert.strictEqual(code, 0); ok(); } catch (e) { no(e); } });
    c.stdin.end('round trip');
  }));
});

check('child_process.fork: no IPC channel on LeptOS', () => within(10000, new Promise((ok, no) => {
  if (!process.env.LEPTOS_PATHS) return ok();
  const m = path.join(TMP, 'child.js');
  fs.writeFileSync(m, 'process.send("hello"); setTimeout(() => {}, 3000);');
  let c;
  try {
    c = cp.fork(m, [], { execArgv: [] });
  } catch (e) {
    return ok();                        // refused at once
  }
  c.on('message', () => { c.kill(); no(new Error('a message came over IPC')); });
  c.on('error', () => ok());            // or refused when it starts
  c.on('exit', () => ok());             // or the child could not send
  setTimeout(() => { c.kill(); no(new Error('fork neither failed nor ended')); }, 8000);
})));

check('process and os', () => {
  assert.ok(process.memoryUsage().rss > 0);
  assert.ok(process.cpuUsage().user >= 0);
  assert.ok(typeof process.hrtime.bigint() === 'bigint');
  assert.ok(os.cpus().length >= 1);
  assert.ok(os.totalmem() > 0);
  assert.ok(os.networkInterfaces().lo);
  assert.ok(os.hostname().length > 0);
  assert.ok(process.resourceUsage().maxRSS >= 0);
});

check('process.report', () => {
  const r = process.report.getReport();
  assert.strictEqual(r.header.nodejsVersion, 'v16.20.2');
  assert.ok(r.javascriptStack);
  assert.ok(r.userLimits && r.userLimits.open_files);
});

check('timers, microtasks, AsyncLocalStorage', async () => {
  const order = [];
  setTimeout(() => order.push('timeout'), 0);
  setImmediate(() => order.push('immediate'));
  process.nextTick(() => order.push('tick'));
  queueMicrotask(() => order.push('micro'));
  await require('timers/promises').setTimeout(20);
  assert.deepStrictEqual(order.slice(0, 2).sort(), ['micro', 'tick']);
  assert.deepStrictEqual(order.slice(2).sort(), ['immediate', 'timeout']);
  const { AsyncLocalStorage } = require('async_hooks');
  const als = new AsyncLocalStorage();
  const v = await als.run(7, async () => { await null; return als.getStore(); });
  assert.strictEqual(v, 7);
});

check('modules: ESM, JSON, a user module folder', async () => {
  fs.writeFileSync(path.join(TMP, 'm.mjs'), 'export const v = await Promise.resolve(41) + 1;');
  assert.strictEqual((await import(path.join(TMP, 'm.mjs'))).v, 42);
  fs.writeFileSync(path.join(TMP, 'd.json'), '{"a": [1, 2]}');
  assert.deepStrictEqual(require(path.join(TMP, 'd.json')).a, [1, 2]);
  // HOME/.node_modules is on the global search path.
  const home = path.join(TMP, 'home');
  fs.mkdirSync(path.join(home, '.node_modules', 'leftpad'), { recursive: true });
  fs.writeFileSync(path.join(home, '.node_modules', 'leftpad', 'index.js'),
    'module.exports = (s, n) => String(s).padStart(n);');
  const r = cp.spawnSync(process.execPath, ['-e', 'console.log(require("leftpad")(7, 3))'],
    { env: { ...process.env, HOME: home }, cwd: TMP });
  assert.strictEqual(r.stdout.toString(), '  7\n', r.stderr.toString());
});

check('many descriptors at once (LeptOS gives 32)', async () => {
  const fds = [];
  try {
    for (let i = 0; i < 12; i++) fds.push(fs.openSync(path.join(TMP, `f${i}`), 'w'));
  } finally {
    fds.forEach((fd) => fs.closeSync(fd));
  }
});

(async () => {
  let failed = 0;
  for (const [name, fn] of checks) {
    try {
      await fn();
      console.log(`ok ${name}`);
    } catch (e) {
      failed++;
      console.log(`FAIL ${name}: ${e && e.stack ? e.stack.split('\n').slice(0, 3).join(' | ') : e}`);
    }
  }
  fs.rmSync(TMP, { recursive: true, force: true });
  console.log(`${checks.length - failed} of ${checks.length} checks pass`);
  process.exit(failed ? 1 : 0);
})();

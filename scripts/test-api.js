// Local test: runs the serverless handler with fake request/response objects.
// Usage: node scripts/test-api.js      (requires vendor/loganalyzer to exist)
const assert = require('node:assert');
const fs = require('node:fs');
const path = require('node:path');
const handler = require('../api/analyze.js');

const sample = fs.readFileSync(path.join(__dirname, '..', 'sample', 'sample.log'), 'utf8');

function call(method, body) {
  return new Promise((resolve) => {
    const res = {
      statusCode: 200, headers: {},
      setHeader(k, v) { this.headers[k] = v; },
      status(c) { this.statusCode = c; return this; },
      json(o) { resolve({ status: this.statusCode, body: o }); return this; },
    };
    handler({ method, body }, res);
  });
}

(async () => {
  let r = await call('GET', {});
  assert.strictEqual(r.status, 405);

  r = await call('POST', { log: '' });
  assert.strictEqual(r.status, 400);

  r = await call('POST', { log: sample, options: { level: 'ERROR', module: 'db' } });
  assert.strictEqual(r.status, 200);
  assert.ok(r.body.stdout.includes('Deadlock detected'), 'expected deadlock line');
  assert.strictEqual(r.body.stdout.trim().split('\n').length, 4);

  r = await call('POST', { log: sample, options: { mode: 'top', top: 2, level: 'ERROR' } });
  assert.ok(r.body.stdout.includes('Connection timeout after # ms on pool #'));

  r = await call('POST', { log: sample, options: { mode: 'stats' } });
  assert.ok(r.body.stdout.includes('by level'));

  r = await call('POST', { log: sample, options: { mode: 'bursts', burstSeconds: 1, burstCount: 3 } });
  assert.ok(r.body.stdout.includes('4 entries'));

  r = await call('POST', { log: sample, options: { grep: 'deadlock', context: 1 } });
  assert.ok(r.body.stdout.includes('>'), 'context marker expected');

  // bad input must be rejected, never executed
  r = await call('POST', { log: sample, options: { module: 'db; rm -rf /' } });
  assert.strictEqual(r.status, 400);
  r = await call('POST', { log: sample, options: { level: 'NOPE' } });
  assert.strictEqual(r.status, 400);
  r = await call('POST', { log: sample, options: { from: 'yesterday' } });
  assert.strictEqual(r.status, 400);

  // text that is not a log at all -> the C++ program reports it, API stays 200
  r = await call('POST', { log: 'hello world\nthis is not a log' });
  assert.strictEqual(r.status, 200);
  assert.notStrictEqual(r.body.exitCode, 0);
  assert.ok(r.body.stderr.includes('no valid log entries'));

  // too large
  r = await call('POST', { log: 'x'.repeat(5 * 1024 * 1024) });
  assert.strictEqual(r.status, 413);

  console.log('All API tests passed.');
})().catch((e) => { console.error(e); process.exit(1); });

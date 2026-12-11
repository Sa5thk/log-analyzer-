// Vercel serverless function: POST /api/analyze
// Receives log text + options as JSON, runs the C++ binary on it, returns the text output.
//
// SAFETY: the browser never sends raw command-line arguments. We build the argument
// list ourselves from a whitelist of validated fields and run the program with
// execFile (no shell), so nothing the user types can be executed as a command.
const { execFile } = require('node:child_process');
const crypto = require('node:crypto');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');

const MAX_LOG_BYTES = 4 * 1024 * 1024 - 100 * 1024; // Vercel's request limit is ~4.5 MB
const MAX_OUTPUT_CHARS = 1000000;                   // keep the response well under 4.5 MB
const LEVELS = ['TRACE', 'DEBUG', 'INFO', 'WARN', 'ERROR', 'FATAL'];
const TIME_RE = /^\d{4}-\d{2}-\d{2}([ T]\d{2}:\d{2}:\d{2}(\.\d{1,3})?)?$/;
const NAME_RE = /^[A-Za-z0-9_.:-]{1,64}$/;

function clampInt(value, min, max, fallback) {
  const n = Number.parseInt(value, 10);
  if (Number.isNaN(n)) return fallback;
  return Math.min(max, Math.max(min, n));
}

function level(value, label) {
  const v = String(value).toUpperCase();
  if (!LEVELS.includes(v)) throw new Error(`Invalid ${label}: ${value}`);
  return v;
}

function text(value, label, max) {
  const v = String(value).trim();
  if (v.length > max) throw new Error(`${label} is too long (max ${max} characters)`);
  return v;
}

function buildArgs(o) {
  const args = [];
  if (o.level) args.push('--level', level(o.level, 'level'));
  if (o.minLevel) args.push('--min-level', level(o.minLevel, 'minimum level'));
  if (o.module) {
    const m = text(o.module, 'module', 64);
    if (!NAME_RE.test(m)) throw new Error('Module may only contain letters, digits, _ . : -');
    args.push('--module', m);
  }
  if (o.keyword) args.push('--keyword', text(o.keyword, 'keyword', 100));
  if (o.grep) args.push('--grep', text(o.grep, 'text search', 200));
  for (const [key, flag] of [['from', '--from'], ['to', '--to']]) {
    if (o[key]) {
      const t = text(o[key], key, 30);
      if (!TIME_RE.test(t)) throw new Error(`"${key}" must look like 2026-12-11 or 2026-12-11 10:30:00`);
      args.push(flag, t);
    }
  }

  args.push('--limit', String(clampInt(o.limit, 1, 1000, 100)));
  const ctx = clampInt(o.context, 0, 10, 0);
  if (ctx > 0) args.push('--context', String(ctx));
  if (['time', 'level', 'module', 'length'].includes(o.sort)) args.push('--sort', o.sort);
  if (o.desc === true) args.push('--desc');

  switch (o.mode || 'entries') {
    case 'entries': break;
    case 'count': args.push('--count'); break;
    case 'stats': args.push('--stats'); break;
    case 'top': args.push('--top', String(clampInt(o.top, 1, 50, 10))); break;
    case 'histogram': {
      const unit = ['second', 'minute', 'hour', 'day'].includes(o.histogram) ? o.histogram : 'minute';
      args.push('--histogram', unit);
      break;
    }
    case 'bursts': {
      const sec = clampInt(o.burstSeconds, 1, 3600, 5);
      const cnt = clampInt(o.burstCount, 2, 100000, 10);
      args.push('--bursts', `${sec}:${cnt}`);
      break;
    }
    default: throw new Error('Unknown mode');
  }
  return args;
}

// Vercel may not keep the executable bit on bundled files, so copy the binary
// to /tmp (the only writable folder) and mark it executable.
function findBinary() {
  // Where the bundled file may live depends on how the platform lays out the function.
  const candidates = [
    path.join(process.cwd(), 'vendor', 'loganalyzer'),
    path.join(__dirname, '..', 'vendor', 'loganalyzer'),
    path.join('/var/task', 'vendor', 'loganalyzer'),
  ];
  for (const c of candidates) if (fs.existsSync(c)) return c;
  throw new Error('Analyzer binary not found. Checked: ' + candidates.join(', '));
}

function prepareBinary() {
  const dst = path.join(os.tmpdir(), 'loganalyzer');
  if (fs.existsSync(dst)) return dst;
  const tmp = `${dst}.${process.pid}.${Date.now()}`;
  fs.copyFileSync(findBinary(), tmp);
  fs.chmodSync(tmp, 0o755);
  fs.renameSync(tmp, dst);
  return dst;
}

function run(bin, args) {
  return new Promise((resolve) => {
    execFile(bin, args, { timeout: 20000, maxBuffer: 8 * 1024 * 1024 }, (err, stdout, stderr) => {
      let exitCode = 0;
      let note = '';
      if (err) {
        exitCode = typeof err.code === 'number' ? err.code : 1;
        if (err.killed) note = 'The analysis took too long and was stopped.';
      }
      let out = stdout;
      if (out.length > MAX_OUTPUT_CHARS) out = out.slice(0, MAX_OUTPUT_CHARS) + '\n... output truncated ...';
      resolve({ stdout: out, stderr: (stderr + (note ? `\n${note}` : '')).trim(), exitCode });
    });
  });
}

module.exports = async function handler(req, res) {
  if (req.method !== 'POST') {
    res.setHeader('Allow', 'POST');
    return res.status(405).json({ error: 'Use POST.' });
  }
  const body = req.body && typeof req.body === 'object' ? req.body : {};
  const log = typeof body.log === 'string' ? body.log : '';
  if (!log.trim()) return res.status(400).json({ error: 'Please paste or upload some log text first.' });
  if (Buffer.byteLength(log) > MAX_LOG_BYTES) {
    return res.status(413).json({ error: 'Log is too large for the web demo (limit about 4 MB). Use the command-line version for big files.' });
  }

  let args;
  try {
    args = buildArgs(body.options && typeof body.options === 'object' ? body.options : {});
  } catch (e) {
    return res.status(400).json({ error: e.message });
  }

  const file = path.join(os.tmpdir(), `log-${crypto.randomUUID()}.log`);
  try {
    fs.writeFileSync(file, log);
    const result = await run(prepareBinary(), [file, ...args]);
    return res.status(200).json(result);
  } catch (e) {
    return res.status(500).json({ error: `Server error: ${e.message}` });
  } finally {
    fs.rm(file, { force: true }, () => {});
  }
};

module.exports.buildArgs = buildArgs; // exported for tests

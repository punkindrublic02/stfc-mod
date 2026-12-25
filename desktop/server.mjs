import http from 'node:http';
import { readFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

const files = new Map([
  ['/', ['index.html', 'text/html; charset=utf-8']],
  ['/app.js', ['app.js', 'text/javascript; charset=utf-8']],
  ['/readiness.mjs', ['readiness.mjs', 'text/javascript; charset=utf-8']],
  ['/style.css', ['style.css', 'text/css; charset=utf-8']],
  ['/logo.png', ['../assets/stfc-mod-logo.png', 'image/png']],
]);
const paths = new Map([
  ['scans', '/mod-overlay/quick-scans?limit=50'],
  ['intel', '/mod-overlay/overlay-intel?limit=25'],
  ['events', '/mod-overlay/event-tracking?limit=50'],
  ['alerts', '/mod-overlay/alerts?status=open&limit=50'],
]);

export function createCompanion({ port = 8788, fetcher = fetch } = {}) {
  let snapshot = { players: [], pm: {} }, received = 0;
  let commands = [];
  const server = http.createServer(async (req, res) => {
    const host = req.headers.host;
    if (![String(port), String(server.address()?.port)].some(p => host === `127.0.0.1:${p}` || host === `localhost:${p}`)) {
      res.writeHead(403); res.end('Local access only'); return;
    }
    res.setHeader('Cache-Control', 'no-store');
    res.setHeader('X-Content-Type-Options', 'nosniff');
    res.setHeader('Content-Security-Policy', "default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'");
    const json = (code, value) => { res.writeHead(code, { 'Content-Type': 'application/json' }); res.end(JSON.stringify(value)); };
    const url = new URL(req.url, 'http://127.0.0.1');
    try {
      if (req.method === 'GET' && url.pathname === '/api/state') {
        json(200, { ...snapshot, app: 'stfc-desktop-companion', received_at: received, native_connected: received > 0 && Date.now() - received < 12000 }); return;
      }
      if (req.method === 'GET' && url.pathname.startsWith('/api/local/')) {
        const target = paths.get(url.pathname.slice('/api/local/'.length));
        if (!target) { json(404, { error: 'Unknown view' }); return; }
        try {
          const response = await fetcher(`http://127.0.0.1:8787${target}`, { signal: AbortSignal.timeout(2500) });
          if (!response.ok) throw new Error(`Local sync returned ${response.status}`);
          json(200, await response.json());
        } catch { json(503, { error: 'Local sync unavailable on port 8787' }); }
        return;
      }
      if (req.method === 'POST' && ['/api/native', '/api/commands'].includes(url.pathname)) {
        const origin = req.headers.origin;
        if ((url.pathname === '/api/native' && origin) || (origin && origin !== `http://${host}`)
            || !req.headers['content-type']?.startsWith('application/json')) {
          json(403, { error: 'Rejected origin or content type' }); return;
        }
        let size = 0, chunks = [];
        for await (const chunk of req) {
          size += chunk.length;
          if (size > 2 * 1024 * 1024) { json(413, { error: 'Request too large' }); return; }
          chunks.push(chunk);
        }
        let body;
        try { body = JSON.parse(Buffer.concat(chunks).toString('utf8')); }
        catch { json(400, { error: 'Invalid JSON' }); return; }
        if (!body || typeof body !== 'object' || Array.isArray(body)) { json(400, { error: 'Expected object' }); return; }
        if (url.pathname === '/api/native') {
          if (body.version !== 1 || !Array.isArray(body.players) || body.players.length > 2000) {
            json(400, { error: 'Unsupported snapshot' }); return;
          }
          // Commands never carry across an account switch.
          if (snapshot.pm?.account_id !== body.pm?.account_id) commands = [];
          snapshot = { version: 1, players: body.players, pm: body.pm ?? {} };
          received = Date.now();
          const ready = commands.filter(c => c.expires > received).map(c => c.body);
          commands = [];
          json(200, { commands: ready }); return;
        }
        if (!received || Date.now() - received >= 12000) { json(409, { error: 'Mod is not connected' }); return; }
        if (!snapshot.pm?.account_id) { json(409, { error: 'Waiting for game account identity' }); return; }
        const action = body.action;
        if (!['approve', 'remove', 'clear', 'options'].includes(action)) { json(400, { error: 'Unknown action' }); return; }
        const clean = { action };
        if (action === 'approve' || action === 'remove') {
          if (typeof body.player_id !== 'string' || !body.player_id.trim() || body.player_id.length > 256) {
            json(400, { error: 'Player ID required' }); return;
          }
          clean.player_id = body.player_id.trim();
        }
        if (action === 'options') for (const key of ['enabled', 'allow_alliance', 'auto_block']) {
          if (key in body) { if (typeof body[key] !== 'boolean') { json(400, { error: 'Invalid option' }); return; } clean[key] = body[key]; }
        }
        if (commands.length >= 100) { json(429, { error: 'Command queue full' }); return; }
        commands.push({ body: clean, expires: Date.now() + 15000 });
        json(202, { queued: true }); return;
      }
      if (req.method === 'GET' && files.has(url.pathname)) {
        const [name, type] = files.get(url.pathname);
        res.writeHead(200, { 'Content-Type': type });
        res.end(await readFile(new URL(name, import.meta.url))); return;
      }
      json(404, { error: 'Not found' });
    } catch (error) {
      if (!res.headersSent) json(500, { error: 'Companion request failed' });
      else res.end();
    }
  });
  return server;
}

export function isMainModule(path, moduleURL) {
  return Boolean(path) && pathToFileURL(resolve(path)).href === moduleURL;
}

if (isMainModule(process.argv[1], import.meta.url)) {
  const server = createCompanion();
  server.listen(8788, '127.0.0.1', () => console.log('STFC desktop: http://127.0.0.1:8788'));
  server.on('error', error => { console.error(error.message); process.exitCode = 1; });
}

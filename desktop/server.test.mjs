import { test } from 'node:test';
import assert from 'node:assert/strict';
import { once } from 'node:events';
import http from 'node:http';
import { createCompanion, isMainModule } from './server.mjs';
import { resolve } from 'node:path';
import { pathToFileURL, fileURLToPath } from 'node:url';
import { estimate } from './readiness.mjs';

test('main-module detection handles native paths and encoded characters on each platform', () => {
  const path = resolve('folder with spaces', 'companion #1.mjs');
  assert.equal(isMainModule(path, pathToFileURL(path).href), true);
  assert.equal(isMainModule(fileURLToPath(import.meta.url), import.meta.url), true);
  assert.equal(isMainModule(undefined, import.meta.url), false);
  assert.equal(isMainModule(resolve('another.mjs'), import.meta.url), false);
});

test('readiness excludes duplicates, expired, unknown, stale and disconnected buffs', () => {
  const row = { buffs_known: true, observed_at: 1000, artifact_level: 12, buffs: [
    { id: '1', expiry: 1600, percent: 4 }, { id: '1', expiry: 1500, percent: 4 },
    { id: '2', expiry: 1030, percent: 4 }, { id: '3', expiry: 0, percent: 4 },
    { id: '4', expiry: 1600, percent: 0 }, { id: '5', expiry: 1600, percent: 99 },
  ] };
  const value = estimate(row, 1010, 60);
  assert.equal(value.percent, 16); assert.equal(value.stacks, 1); assert.equal(value.unknown, 1);
  assert.equal(value.next, 1030); assert.equal(value.incomplete, true);
  assert.equal(estimate(row, 1100, 0, 30).percent, 12);
  assert.equal(estimate(row, 1010, 0, 600, false).percent, 12);
  assert.equal(estimate({ buffs: [] }, 1000).artifactKnown, false);
});

test('local server isolates origins and accounts and validates commands', async () => {
  const server = createCompanion({ port: 0, fetcher: async () => { throw new Error('offline'); } });
  server.listen(0, '127.0.0.1'); await once(server, 'listening');
  const base = `http://127.0.0.1:${server.address().port}`;
  const post = (path, value, headers = {}) => fetch(base + path, { method: 'POST', headers: { 'Content-Type': 'application/json', ...headers }, body: JSON.stringify(value) });
  try {
    assert.equal((await fetch(base)).status, 200);
    assert.equal((await fetch(base + '/readiness.mjs')).status, 200);
    assert.equal((await post('/api/commands', { action: 'clear' })).status, 409);
    assert.equal((await post('/api/native', { version: 1, players: [] }, { Origin: 'https://evil.example' })).status, 403);
    const snapshot = { version: 1, players: [], pm: { account_id: 'fixture-account' } };
    assert.equal((await post('/api/native', snapshot)).status, 200);
    assert.equal((await post('/api/commands', { action: 'options', enabled: 'yes' })).status, 400);
    assert.equal((await post('/api/commands', { action: 'clear' }, { Origin: 'https://evil.example' })).status, 403);
    assert.equal((await post('/api/commands', { action: 'approve', player_id: 'fixture-ally' }, { Origin: base })).status, 202);
    const reply = await (await post('/api/native', snapshot)).json();
    assert.deepEqual(reply.commands, [{ action: 'approve', player_id: 'fixture-ally' }]);
    assert.deepEqual((await (await post('/api/native', snapshot)).json()).commands, []);
    await post('/api/commands', { action: 'clear' });
    assert.deepEqual((await (await post('/api/native', { ...snapshot, pm: { account_id: 'different' } })).json()).commands, []);
    assert.equal((await fetch(base + '/api/local/scans')).status, 503);
    assert.equal((await fetch(base + '/api/local/arbitrary')).status, 404);
    const status = await new Promise((resolve, reject) => {
      http.get(base + '/api/state', { headers: { Host: 'evil.example' } }, response => {
        response.resume(); resolve(response.statusCode);
      }).on('error', reject);
    });
    assert.equal(status, 403);
  } finally { server.closeAllConnections(); await new Promise(resolve => server.close(resolve)); }
});

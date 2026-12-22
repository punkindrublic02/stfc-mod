import { estimate as estimateReadiness } from '/readiness.mjs';
const $ = id => document.getElementById(id);
const selected = new Set();
let state = { players: [], pm: {}, native_connected: false }, tab = 'strongholds';
let syncing = false;
const titles = { strongholds: 'Stronghold readiness', scans: 'Scans & shields', battles: 'Recent battles', events: 'Events & alerts', pm: 'Private message protection' };
const node = (tag, className = '', text) => { const e = document.createElement(tag); e.className = className; if (text !== undefined) e.textContent = String(text); return e; };
const showNotice = text => { $('notice').textContent = text; $('notice').hidden = !text; };
const clamp = (value, lo, hi) => Math.max(lo, Math.min(hi, Number(value) || 0));
const fmtTime = s => Number.isFinite(s) && s > 0 ? `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}` : '-';

function estimate(row, now) {
  const value = estimateReadiness(row, now, clamp($('delay').value, 0, 600), clamp($('age').value, 30, 600), state.native_connected);
  return { ...value, artifact: value.artifactKnown };
}

function renderStrongholds() {
  const now = Math.floor(Date.now() / 1000), search = $('search').value.toLowerCase();
  const rows = Array.isArray(state.players) ? state.players : [];
  const body = $('players'); body.replaceChildren();
  let total = 0, count = 0, incomplete = 0;
  for (const row of rows) {
    const e = estimate(row, now);
    if (selected.has(row.id)) { total += e.percent; count++; if (e.incomplete) incomplete++; }
    const name = row.name || (row.self ? 'You' : row.id);
    if (!`${name} ${row.id}`.toLowerCase().includes(search)) continue;
    const tr = node('tr');
    const checkCell = node('td'), check = node('input'); check.type = 'checkbox'; check.checked = selected.has(row.id);
    check.setAttribute('aria-label', `Include ${name}`);
    check.addEventListener('change', () => { if (check.checked) selected.add(row.id); else selected.delete(row.id); renderStrongholds(); });
    checkCell.append(check); tr.append(checkCell);
    const player = node('td'); player.append(node('div', '', name), node('small', '', row.source || 'No ship observation')); player.title = row.id; tr.append(player);
    tr.append(node('td', e.artifact ? '' : 'muted', e.artifact ? `${row.artifact_level}%` : 'Unknown'));
    tr.append(node('td', e.fresh ? '' : 'muted', e.fresh ? e.stacks : row.buffs_known ? 'Stale' : 'Unknown'));
    tr.append(node('td', e.next && e.next - now < 60 ? 'warn-text' : '', e.next ? fmtTime(e.next - now) : e.unknown ? 'Unknown' : '-'));
    tr.append(node('td', e.incomplete ? 'muted' : 'good-text', `${Number(e.percent.toFixed(2))}%${e.incomplete ? ' + ?' : ''}`));
    tr.append(node('td', 'muted', row.observed_at > 0 ? `${Math.max(0, now - row.observed_at)}s ago` : 'Not received'));
    body.append(tr);
  }
  if (!body.children.length) { const tr = node('tr'), td = node('td', 'empty', search ? 'No matching players' : state.native_connected ? 'Open the alliance roster, then select an alliance ship in space.' : 'Waiting for the desktop-enabled mod. The browser is ready.'); td.colSpan = 7; tr.append(td); body.append(tr); }
  $('total').textContent = `${Number(total.toFixed(2))}%`;
  $('selected-count').textContent = count; $('incomplete').textContent = incomplete; $('progress').value = Math.min(100, total);
  $('readiness').textContent = !count ? 'Select participants' : incomplete ? 'Estimate incomplete; verify missing observations' : total >= 100 ? 'Observed contribution reaches target' : `${Number((100 - total).toFixed(2))}% below target`;
}

async function command(body) {
  try {
    const response = await fetch('/api/commands', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });
    const result = await response.json();
    if (!response.ok) throw new Error(result.error || 'Request failed');
    showNotice('Change queued. Confirmation appears after the mod sends its next snapshot.');
  } catch (error) { showNotice(error.message); }
}

function renderPm() {
  const pm = state.pm ?? {};
  for (const [id, key] of [['pm-enabled', 'enabled'], ['pm-alliance', 'allow_alliance'], ['pm-block', 'auto_block']]) {
    $(id).checked = Boolean(pm[key]); $(id).disabled = !state.native_connected || (key === 'auto_block' && !pm.block_available);
  }
  $('pm-status').textContent = `${pm.dispatch_hook ? 'Filter hook connected' : 'Filter hook unavailable'} | Roster: ${pm.roster_ready ? pm.member_count : 'not loaded'} | ${pm.last_action || ''}`;
  const approved = $('approved'); approved.replaceChildren();
  for (const id of pm.approved ?? []) {
    const line = node('div', 'message'); line.append(node('div', '', id));
    const button = node('button', '', 'Remove approval'); button.disabled = !state.native_connected; button.onclick = () => command({ action: 'remove', player_id: id }); line.append(button); approved.append(line);
  }
  if (!approved.children.length) approved.append(node('p', 'muted', 'No individually approved players.'));
  const review = $('review'); review.replaceChildren();
  for (const item of [...(pm.review ?? [])].reverse()) {
    const line = node('div', 'message'), content = node('div');
    content.append(node('strong', '', item.sender_name || item.sender_id), node('small', '', item.sender_id), node('p', '', item.text));
    const button = node('button', '', 'Approve sender'); button.disabled = !state.native_connected; button.onclick = () => command({ action: 'approve', player_id: item.sender_id });
    line.append(content, button); review.append(line);
  }
  if (!review.children.length) review.append(node('p', 'muted', 'No filtered messages in this session.'));
  $('clear-review').disabled = !state.native_connected;
}

const field = (row, keys) => { for (const key of keys) if (row?.[key] !== undefined && row[key] !== null) return typeof row[key] === 'object' ? JSON.stringify(row[key]).slice(0, 120) : String(row[key]); return '-'; };
const list = value => Array.isArray(value) ? value : value?.items ?? value?.events ?? value?.rows ?? value?.data ?? [];
function table(id, data, columns, empty) {
  const target = $(id); target.replaceChildren();
  if (!Array.isArray(data) || !data.length) { target.append(node('p', 'empty', empty)); return; }
  const wrapper = node('div', 'table-scroll'), t = node('table'), head = node('thead'), hr = node('tr'), body = node('tbody');
  for (const [name] of columns) hr.append(node('th', '', name)); head.append(hr); t.append(head);
  for (const row of data) { const tr = node('tr'); for (const [, keys] of columns) tr.append(node('td', '', field(row, keys))); body.append(tr); }
  t.append(body); wrapper.append(t); target.append(wrapper);
}

async function refreshLocal() {
  if (tab === 'strongholds' || tab === 'pm') return;
  const keys = tab === 'scans' ? ['scans'] : tab === 'battles' ? ['intel'] : ['events', 'alerts'];
  try {
    const results = await Promise.all(keys.map(async key => { const r = await fetch(`/api/local/${key}`); const body = await r.json(); if (!r.ok) throw new Error(body.error); return body; }));
    $('local-status').textContent = 'Local sync connected'; $('local-status').className = 'badge good';
    if (tab === 'scans') table('scan-table', list(results[0]), [['Player', ['owner_name', 'owner_id', 'owner_user_id']], ['Alliance', ['owner_alliance_id', 'alliance_tag']], ['Level', ['owner_level']], ['Shield expiry', ['shield_expiry_time']], ['Captured', ['captured_at', 'updated_at']]], 'No scan records returned.');
    if (tab === 'battles') table('battle-table', results[0].battle_summary ?? [], [['Time', ['battle_time', 'created_at']], ['Player', ['player_name', 'display_name', 'player_id']], ['Ship', ['ship_name']], ['Opponent', ['opponent_name', 'opponent_ship_name']], ['Result', ['result', 'outcome']], ['Damage', ['damage', 'damage_dealt_per_round']], ['Mitigation', ['mitigation', 'avg_overall_mitigation_pct']]], 'No recent battles returned.');
    if (tab === 'events') {
      table('event-table', list(results[0]), [['Event', ['name', 'event_name', 'title']], ['Starts', ['start_at', 'start_time', 'starts_at']], ['Ends', ['end_at', 'end_time', 'ends_at']], ['Status', ['status']]], 'No active events returned.');
      table('alert-table', list(results[1]), [['Type', ['alert_type', 'type']], ['Details', ['message', 'detail', 'title']], ['Severity', ['severity']], ['Updated', ['updated_at', 'created_at']]], 'No open alerts returned.');
    }
  } catch (error) {
    $('local-status').textContent = 'Local sync unavailable'; $('local-status').className = 'badge bad';
    showNotice(error.message || 'Local sync is unavailable. Strongholds and PM protection use the mod connection separately.');
  }
}

async function refreshState() {
  if (syncing) return;
  syncing = true;
  try {
    const r = await fetch('/api/state'); if (!r.ok) throw new Error('Desktop service unavailable'); state = await r.json();
    $('native-status').textContent = state.native_connected ? 'Mod connected' : 'Waiting for mod'; $('native-status').className = `badge ${state.native_connected ? 'good' : 'bad'}`;
    $('updated').textContent = state.received_at ? `Last game snapshot ${new Date(state.received_at).toLocaleTimeString()}` : 'No game snapshot received';
    if (tab === 'strongholds') renderStrongholds(); if (tab === 'pm') renderPm();
  } catch (error) { state.native_connected = false; $('native-status').textContent = 'Desktop service offline'; $('native-status').className = 'badge bad'; showNotice(error.message); renderStrongholds(); }
  finally { syncing = false; }
}

for (const button of document.querySelectorAll('[data-tab]')) button.addEventListener('click', () => {
  tab = button.dataset.tab;
  for (const view of document.querySelectorAll('.view')) view.hidden = view.id !== tab;
  for (const item of document.querySelectorAll('[data-tab]')) item.setAttribute('aria-selected', String(item === button));
  $('view-title').textContent = titles[tab]; showNotice(''); refreshState(); refreshLocal();
});
for (const id of ['delay', 'age', 'search']) $(id).addEventListener('input', renderStrongholds);
for (const [id, key] of [['pm-enabled', 'enabled'], ['pm-alliance', 'allow_alliance'], ['pm-block', 'auto_block']]) $(id).addEventListener('change', () => {
  if (key === 'auto_block' && $(id).checked && !confirm('Enable game blocking? This can affect messages outside private chat.')) { $(id).checked = false; return; }
  command({ action: 'options', [key]: $(id).checked });
});
$('approve-form').addEventListener('submit', event => { event.preventDefault(); command({ action: 'approve', player_id: $('approve-id').value }); $('approve-id').value = ''; });
$('clear-review').onclick = () => command({ action: 'clear' });
refreshState(); setInterval(refreshState, 2000); setInterval(refreshLocal, 10000);

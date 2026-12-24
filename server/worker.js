// Not Meow groups: a Cloudflare Worker with a D1 database (schema.sql).
// The app talks to it only when something happens: you finish focus time, open
// the Friends screen, place a bet or collect what a week's bet gave.
//
// A member is a random id plus a secret only the app knows (the server keeps its
// SHA-256). The app sends "Authorization: Bearer <id>.<secret>".

const MAX_MEMBERS = 20;
const BET_MIN = 10, BET_MAX = 100;
const GOAL_MIN = 30, GOAL_MAX = 60 * 60;     // minutes in a week
const CATS = ['misifus', 'triki', 'dami', 'luna', 'higgs', 'molly', 'felix', 'pulga', 'panpan', 'biscuit'];
const LETTERS = 'ABCDEFGHJKLMNPQRSTUVWXYZ';

// ---- small pieces ----------------------------------------------------------------------
const json = (v, status = 200) => new Response(JSON.stringify(v), {
  status, headers: { 'content-type': 'application/json; charset=utf-8', 'cache-control': 'no-store' },
});
const fail = (status, why) => json({ error: why }, status);
function hex(buf) { return [...new Uint8Array(buf)].map(b => b.toString(16).padStart(2, '0')).join(''); }
async function sha256(s) { return hex(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(s))); }
function random(n, alphabet) {
  const b = crypto.getRandomValues(new Uint8Array(n));
  return alphabet ? [...b].map(x => alphabet[x % alphabet.length]).join('') : hex(b);
}
function cleanName(s) {
  s = String(s || '').replace(/[\u0000-\u001f\u007f<>]/g, '').trim();
  return [...s].slice(0, 24).join('');
}
function int(v, lo, hi, dflt) { v = Number.isFinite(+v) ? Math.trunc(+v) : dflt; return Math.min(hi, Math.max(lo, v)); }

// ISO week of a moment, like 2027-W02. Weeks start on Monday.
export function isoWeek(ms) {
  const d = new Date(ms); const day = (d.getUTCDay() + 6) % 7;
  const thu = new Date(Date.UTC(d.getUTCFullYear(), d.getUTCMonth(), d.getUTCDate() - day + 3));
  const jan4 = new Date(Date.UTC(thu.getUTCFullYear(), 0, 4));
  const w = 1 + Math.round(((thu - jan4) / 86400000 - 3 + ((jan4.getUTCDay() + 6) % 7)) / 7);
  return `${thu.getUTCFullYear()}-W${String(w).padStart(2, '0')}`;
}
const validWeek = w => /^\d{4}-W\d{2}$/.test(w || '');

// A week stays open for late hours until 24 hours after it ended in every time zone
// (14 hours of margin for those): Tuesday 14:00 UTC. Before that instant nobody can
// collect; from it on no hours come in, so everyone collects from the same numbers.
// Both routes ask this one function: bets would make croquetas if they ever overlapped.
const ZONES = 14 * 3600e3, LATE = 24 * 3600e3;
export const weekClosed = (week, now) => week < isoWeek(now - ZONES - LATE);

// What a closed week's bets give back: each one who met their goal gets their bet
// back plus a share of what the others lost, by the size of their bet. If nobody
// met it, nobody gets anything back.
export function payouts(rows) {   // rows: { member, goal, bet, minutes }
  const won = rows.filter(r => r.minutes >= r.goal), lost = rows.filter(r => r.minutes < r.goal);
  const pot = lost.reduce((a, r) => a + r.bet, 0), stake = won.reduce((a, r) => a + r.bet, 0);
  const out = {};
  for (const r of lost) out[r.member] = 0;
  let given = 0;
  won.forEach(r => { const share = stake ? Math.floor(pot * r.bet / stake) : 0; out[r.member] = r.bet + share; given += share; });
  if (won.length && pot - given > 0) out[won[0].member] += pot - given;   // the leftover croquetas go to the first one
  return out;
}

async function who(req, env) {
  const h = req.headers.get('authorization') || '';
  const m = /^Bearer ([0-9a-f]{16})\.([0-9a-f]{32})$/.exec(h);
  if (!m) return null;
  const row = await env.DB.prepare('SELECT * FROM members WHERE id = ?').bind(m[1]).first();
  if (!row || row.secret_hash !== await sha256(m[2])) return null;
  return row;
}
async function isIn(env, code, id) {
  return !!(await env.DB.prepare('SELECT 1 FROM membership WHERE code = ? AND member = ?').bind(code, id).first());
}

// ---- the routes ------------------------------------------------------------------------
export default {
  async fetch(req, env) {
    try { return await route(req, env, Date.now()); }
    catch (e) { return fail(500, 'server'); }
  },
};

export async function route(req, env, now) {
  // On notmeow.daniui.dev the Worker answers under /api (the landing page has the rest of the site).
  const url = new URL(req.url); const p = url.pathname.replace(/^\/api(?=\/|$)/, '').replace(/\/+$/, ''); const m = req.method;
  const body = m === 'POST' || m === 'PUT' ? await req.json().catch(() => ({})) : {};
  if (p === '/v1' || p === '') return json({ ok: true, name: 'Not Meow groups' });

  if (p === '/v1/members' && m === 'POST') {
    const name = cleanName(body.name);
    if (!name) return fail(400, 'name');
    const id = random(8), secret = random(16);
    await env.DB.prepare('INSERT INTO members (id, secret_hash, name, cat, acc, streak, created) VALUES (?, ?, ?, ?, ?, ?, ?)')
      .bind(id, await sha256(secret), name, CATS.includes(body.cat) ? body.cat : 'misifus', int(body.acc, -1, 63, -1), int(body.streak, 0, 100000, 0), now).run();
    return json({ id, token: `${id}.${secret}` }, 201);
  }

  const me = await who(req, env);
  if (!me) return fail(401, 'who');

  if (p === '/v1/members/me' && m === 'PUT') {
    const name = cleanName(body.name) || me.name;
    await env.DB.prepare('UPDATE members SET name = ?, cat = ?, acc = ?, streak = ? WHERE id = ?')
      .bind(name, CATS.includes(body.cat) ? body.cat : me.cat, int(body.acc, -1, 63, me.acc), int(body.streak, 0, 100000, me.streak), me.id).run();
    return json({ ok: true });
  }
  if (p === '/v1/members/me' && m === 'DELETE') {      // leave everything and be forgotten
    await env.DB.batch([
      env.DB.prepare('DELETE FROM membership WHERE member = ?').bind(me.id),
      env.DB.prepare('DELETE FROM hours WHERE member = ?').bind(me.id),
      env.DB.prepare('DELETE FROM bets WHERE member = ?').bind(me.id),
      env.DB.prepare('DELETE FROM members WHERE id = ?').bind(me.id),
    ]);
    return json({ ok: true });
  }
  if (p === '/v1/members/me/groups' && m === 'GET') {
    const r = await env.DB.prepare('SELECT g.code, g.name FROM groups g JOIN membership s ON s.code = g.code WHERE s.member = ? ORDER BY s.joined').bind(me.id).all();
    return json({ groups: r.results });
  }
  if (p === '/v1/hours' && m === 'POST') {             // a week's focus minutes so far (only ever grows)
    if (!validWeek(body.week) || body.week > isoWeek(now + ZONES)) return fail(400, 'week');
    if (weekClosed(body.week, now)) return fail(400, 'closed');
    const minutes = int(body.minutes, 0, 7 * 24 * 60, 0);
    await env.DB.prepare('INSERT INTO hours (member, week, minutes) VALUES (?, ?, ?) ON CONFLICT (member, week) DO UPDATE SET minutes = MAX(minutes, excluded.minutes)')
      .bind(me.id, body.week, minutes).run();
    return json({ ok: true });
  }
  if (p === '/v1/groups' && m === 'POST') {
    const name = cleanName(body.name) || 'Grupo';
    for (let i = 0; i < 8; i++) {
      const code = random(6, LETTERS);
      const r = await env.DB.prepare('INSERT OR IGNORE INTO groups (code, name, owner, created) VALUES (?, ?, ?, ?)').bind(code, name, me.id, now).run();
      if (r.meta.changes) {
        await env.DB.prepare('INSERT INTO membership (code, member, joined) VALUES (?, ?, ?)').bind(code, me.id, now).run();
        return json({ code, name }, 201);
      }
    }
    return fail(500, 'code');
  }

  const g = /^\/v1\/groups\/([A-Z]{6})(\/[a-z]+)?$/.exec(p);
  if (!g) return fail(404, 'route');
  const code = g[1], what = g[2] || '';
  const group = await env.DB.prepare('SELECT * FROM groups WHERE code = ?').bind(code).first();
  if (!group) return fail(404, 'group');

  if (what === '/join' && m === 'POST') {
    if (await isIn(env, code, me.id)) return json({ code, name: group.name });
    const n = (await env.DB.prepare('SELECT COUNT(*) AS n FROM membership WHERE code = ?').bind(code).first()).n;
    if (n >= MAX_MEMBERS) return fail(409, 'full');
    await env.DB.prepare('INSERT INTO membership (code, member, joined) VALUES (?, ?, ?)').bind(code, me.id, now).run();
    return json({ code, name: group.name });
  }
  if (!(await isIn(env, code, me.id))) return fail(403, 'not_in');

  if (what === '/leave' && m === 'POST') {
    await env.DB.prepare('DELETE FROM membership WHERE code = ? AND member = ?').bind(code, me.id).run();
    return json({ ok: true });
  }
  if (what === '' && m === 'GET') {
    const week = validWeek(url.searchParams.get('week')) ? url.searchParams.get('week') : isoWeek(now);
    const r = await env.DB.prepare(`SELECT m.id, m.name, m.cat, m.acc, m.streak, COALESCE(h.minutes, 0) AS minutes, b.goal, b.bet
      FROM membership s JOIN members m ON m.id = s.member
      LEFT JOIN hours h ON h.member = m.id AND h.week = ?
      LEFT JOIN bets b ON b.member = m.id AND b.code = s.code AND b.week = ?
      WHERE s.code = ? ORDER BY minutes DESC, s.joined`).bind(week, week, code).all();
    return json({
      code, name: group.name, week,
      members: r.results.map(x => ({ name: x.name, cat: x.cat, acc: x.acc, streak: x.streak, minutes: x.minutes,
        me: x.id === me.id, goal: x.goal ?? 0, bet: x.bet ?? 0 })),
    });
  }
  if (what === '/bets' && m === 'POST') {             // once a week, for the week that is running
    const week = body.week;
    const nowWeeks = [isoWeek(now - ZONES), isoWeek(now), isoWeek(now + ZONES)];   // time zones
    if (!validWeek(week) || !nowWeeks.includes(week)) return fail(400, 'week');
    const bet = int(body.bet, BET_MIN, BET_MAX, BET_MIN), goal = int(body.goal, GOAL_MIN, GOAL_MAX, 60);
    const r = await env.DB.prepare('INSERT OR IGNORE INTO bets (code, member, week, goal, bet) VALUES (?, ?, ?, ?, ?)').bind(code, me.id, week, goal, bet).run();
    if (!r.meta.changes) return fail(409, 'already');
    return json({ week, goal, bet }, 201);
  }
  if (what === '/claim' && m === 'POST') {            // what a week that ended gave you, once
    const week = body.week;
    if (!validWeek(week) || !weekClosed(week, now)) return fail(400, 'open');
    const mine = await env.DB.prepare('SELECT * FROM bets WHERE code = ? AND member = ? AND week = ?').bind(code, me.id, week).first();
    if (!mine) return json({ week, payout: 0, bet: 0, won: false, had_bet: false });
    const r = await env.DB.prepare(`SELECT b.member, b.goal, b.bet, COALESCE(h.minutes, 0) AS minutes FROM bets b
      LEFT JOIN hours h ON h.member = b.member AND h.week = b.week WHERE b.code = ? AND b.week = ?`).bind(code, week).all();
    const pay = payouts(r.results)[me.id] || 0;
    const won = (r.results.find(x => x.member === me.id) || {}).minutes >= mine.goal;
    if (mine.claimed) return json({ week, payout: 0, bet: mine.bet, won, had_bet: true, already: true });
    const upd = await env.DB.prepare('UPDATE bets SET claimed = 1 WHERE code = ? AND member = ? AND week = ? AND claimed = 0').bind(code, me.id, week).run();
    if (!upd.meta.changes) return json({ week, payout: 0, bet: mine.bet, won, had_bet: true, already: true });
    return json({ week, payout: pay, bet: mine.bet, won, had_bet: true });
  }
  return fail(404, 'route');
}

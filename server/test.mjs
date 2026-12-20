// Checks for the groups server: node server/test.mjs
import assert from 'node:assert/strict';
import { route, payouts, isoWeek } from './worker.js';
import { localD1 } from './d1-local.mjs';

const env = { DB: localD1() };
let now = Date.UTC(2027, 0, 13, 18);                    // Wednesday of 2027-W02
const call = async (method, path, token, body) => {
  const r = await route(new Request('https://x' + path, { method, headers: token ? { authorization: 'Bearer ' + token } : {}, body: body ? JSON.stringify(body) : undefined }), env, now);
  return { status: r.status, ...(await r.json()) };
};

assert.equal(isoWeek(Date.UTC(2027, 0, 13)), '2027-W02');
assert.equal(isoWeek(Date.UTC(2027, 0, 3)), '2026-W53');
assert.equal(isoWeek(Date.UTC(2026, 11, 31)), '2026-W53');
assert.deepEqual(payouts([{ member: 'a', goal: 60, bet: 20, minutes: 90 }, { member: 'b', goal: 60, bet: 30, minutes: 10 }, { member: 'c', goal: 120, bet: 10, minutes: 120 }]), { a: 40, b: 0, c: 20 });
assert.deepEqual(payouts([{ member: 'a', goal: 60, bet: 20, minutes: 0 }]), { a: 0 });
assert.deepEqual(payouts([{ member: 'a', goal: 60, bet: 20, minutes: 60 }, { member: 'b', goal: 60, bet: 20, minutes: 60 }]), { a: 20, b: 20 });

// under /api, as on notmeow.daniui.dev/api
assert.equal((await call('GET', '/api/v1')).name, 'Not Meow groups');
assert.equal((await call('GET', '/api/v1/members/me/groups', 'bad')).status, 401);

const ana = await call('POST', '/v1/members', null, { name: 'Ana <b>', cat: 'triki', streak: 4 });
assert.equal(ana.status, 201); assert.match(ana.token, /^[0-9a-f]{16}\.[0-9a-f]{32}$/);
const beto = await call('POST', '/v1/members', null, { name: 'Beto', cat: 'nope' });
const caro = await call('POST', '/v1/members', null, { name: 'Caro', cat: 'felix', acc: 3 });
assert.equal((await call('POST', '/v1/members', null, { name: '  ' })).status, 400);
assert.equal((await call('GET', '/v1/members/me/groups', 'bad')).status, 401);
assert.equal((await call('GET', '/v1/members/me/groups', ana.id + '.' + '0'.repeat(32))).status, 401);

const g = await call('POST', '/v1/groups', ana.token, { name: 'Ingeniería' });
assert.equal(g.status, 201); assert.match(g.code, /^[A-Z]{6}$/);
assert.equal((await call('GET', `/v1/groups/${g.code}`, beto.token)).status, 403);       // not in it yet
assert.equal((await call('POST', `/v1/groups/ZZZZZZ/join`, beto.token)).status, 404);
assert.equal((await call('POST', `/v1/groups/${g.code}/join`, beto.token)).name, 'Ingeniería');
await call('POST', `/v1/groups/${g.code}/join`, caro.token);
assert.deepEqual((await call('GET', '/v1/members/me/groups', caro.token)).groups, [{ code: g.code, name: 'Ingeniería' }]);

// hours and bets this week
await call('POST', '/v1/hours', ana.token, { week: '2027-W02', minutes: 200 });
await call('POST', '/v1/hours', ana.token, { week: '2027-W02', minutes: 150 });           // never goes down
await call('POST', '/v1/hours', beto.token, { week: '2027-W02', minutes: 30 });
assert.equal((await call('POST', '/v1/hours', beto.token, { week: '2027-W09', minutes: 30 })).status, 400);  // the future
assert.equal((await call('POST', `/v1/groups/${g.code}/bets`, ana.token, { week: '2027-W02', goal: 180, bet: 40 })).status, 201);
assert.equal((await call('POST', `/v1/groups/${g.code}/bets`, ana.token, { week: '2027-W02', goal: 30, bet: 40 })).status, 409);
await call('POST', `/v1/groups/${g.code}/bets`, beto.token, { week: '2027-W02', goal: 120, bet: 500 });  // kept to 100
assert.equal((await call('POST', `/v1/groups/${g.code}/bets`, caro.token, { week: '2027-W01', goal: 120, bet: 10 })).status, 400);  // gone
let view = await call('GET', `/v1/groups/${g.code}?week=2027-W02`, beto.token);
assert.equal(view.members.length, 3);
assert.deepEqual(view.members.map(x => [x.name, x.minutes, x.bet, x.me]), [['Ana b', 200, 40, false], ['Beto', 30, 100, true], ['Caro', 0, 0, false]]);
assert.equal(view.members[1].cat, 'misifus');
assert.equal((await call('POST', `/v1/groups/${g.code}/claim`, ana.token, { week: '2027-W02' })).status, 400);  // still running

// the next week: Ana met her goal and takes Beto's bet
now += 6 * 86400e3;
let c = await call('POST', `/v1/groups/${g.code}/claim`, ana.token, { week: '2027-W02' });
assert.deepEqual([c.payout, c.won], [140, true]);
assert.equal((await call('POST', `/v1/groups/${g.code}/claim`, ana.token, { week: '2027-W02' })).payout, 0);   // once
c = await call('POST', `/v1/groups/${g.code}/claim`, beto.token, { week: '2027-W02' });
assert.deepEqual([c.payout, c.won, c.bet], [0, false, 100]);
c = await call('POST', `/v1/groups/${g.code}/claim`, caro.token, { week: '2027-W02' });
assert.deepEqual([c.payout, c.had_bet], [0, false]);

// leaving and being forgotten
assert.equal((await call('POST', `/v1/groups/${g.code}/leave`, caro.token)).ok, true);
assert.equal((await call('GET', `/v1/groups/${g.code}`, caro.token)).status, 403);
assert.equal((await call('DELETE', '/v1/members/me', beto.token)).ok, true);
assert.equal((await call('GET', '/v1/members/me/groups', beto.token)).status, 401);
view = await call('GET', `/v1/groups/${g.code}?week=2027-W02`, ana.token);
assert.deepEqual(view.members.map(x => x.name), ['Ana b']);
console.log('server ok');

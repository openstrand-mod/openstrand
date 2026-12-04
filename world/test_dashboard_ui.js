// Optional Node-only browser logic check; no packages, sockets or game required.
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
class Element {
  constructor(tag) { this.tag = tag; this.children = []; this.attrs = {}; this.textContent = ''; this.value = ''; this.hidden = false; this.events = {}; }
  append(n) { this.children.push(n); if (this.tag === 'select' && this.children.length === 1) this.value = n.value; }
  replaceChildren(...items) { this.children = items; if (this.tag === 'select') this.value = ''; }
  setAttribute(k, v) { this.attrs[k] = v; }
  addEventListener(k, fn) { this.events[k] = fn; }
}
const elements = new Map();
const doc = {
  getElementById(id) { if (!elements.has(id)) elements.set(id, new Element(id === 'area' ? 'select' : id)); return elements.get(id); },
  createElement: tag => new Element(tag), createElementNS: (_, tag) => new Element(tag)
};
let answer, storyAnswer, requests = [], pending = [], timers = [];
const ctx = vm.createContext({document: doc, AbortSignal, Date, console, setTimeout: fn => {timers.push(fn); return timers.length;}, clearTimeout() {},
  fetch: async (url, opts) => {requests.push({url, opts});
    if (String(url).includes('story-state')) return storyAnswer;
    return pending.length ? pending.shift() : answer;}});
// The page's script is one or more raw-string blocks (the story title is its own block for its mutant).
const page = fs.readFileSync(__dirname + '/dashboard.cpp', 'utf8');
const source = [...page.matchAll(/R"JS\(([\s\S]*?)\)JS"/g)].map(m => m[1]).join('\n');
vm.runInContext(source, ctx);
const el = id => doc.getElementById(id);
const allText = n => (n.textContent || '') + n.children.map(allText).join(' ');
const tags = n => [n.tag, ...n.children.flatMap(tags)];
const record = {format: 1, name: '<script>name</script>', time: 1800000000, wait_ms: 3000,
  players: [{name: 'Ann'}], positions: [{name: '<img src=x>', x: 10, y: 20, z: 30, area: 226}], map_on: true,
  structures: [{kind: 'bridge', builder: 'Bob', x: 100, y: 200, z: 300, area: 226, level: 3, likes: 7}],
  jobs: [{name: '<script>job</script>', author: 'Ann', modes: ['coop'], length_m: 300, tier: 'weather', runs: 1, likes: 2, best: [{name: 'Bob', ms: 40000}]}],
  events: [{at: 1800000000, by: 'Ann', kind: 'mule', key: 1, value: 2}], chat_on: true,
  chat: [{name: 'Ann', text: '<script>chat</script>'}], health: {connections: 2, relay: {enabled: true, players: 2, frame_bytes: 100}}};
function response(status, data = record) { return {status, ok: status === 200, json: async () => data}; }
async function settle() { for (let i = 0; i < 8; ++i) await Promise.resolve(); }
(async () => {
  answer = response(200); el('token').value = 'secret-token'; el('connect').events.click(); await settle();
  assert.equal(requests[0].url, './coop/dashboard');
  assert.equal(requests[0].opts.headers['X-Coop-Token'], 'secret-token');
  assert.equal(el('token').value, ''); assert.equal(el('data').hidden, false);
  assert.equal(el('title').textContent, '<script>name</script> · live dashboard');
  assert.equal(el('chat').children[0].textContent, 'Ann: <script>chat</script>');
  assert.equal(el('structures').children[0].children[3].textContent, '3');
  assert.match(el('jobs').children[0].textContent, /<script>job<\/script> · Ann · convoy · 300 m/);
  assert.match(el('jobs').children[0].textContent, /Bob 40.0 s/);
  const circle = el('map').children.find(n => n.tag === 'circle');
  const marker = el('map').children.find(n => n.tag === 'rect');
  assert.ok(Number(circle.attrs.cx) < Number(marker.attrs.x));
  assert.ok(Number(circle.attrs.cy) > Number(marker.attrs.y)); // north is upward
  assert.equal(circle.children[0].textContent, '<img src=x> (10.0, 20.0, 30.0)');
  // The group story: a golden order document, its cases and readiness, and the hostile names as text only.
  const named = JSON.parse(fs.readFileSync(__dirname + '/testdata/storystate/named_order.json', 'utf8'));
  named.orders[0].name = '<b>x Delivery';
  named.players[1].name = '<b>x';
  named.orders[0].participants[1].name = '<b>x';
  named.orders[0].participants[1].status = 'ready';
  named.orders[0].ready = {count: 1, of: 2, latched: false};
  named.orders[0].cases = [
    {id: 'u1000.0', unit: 0, where: 'ground', holder: null, holder_name: null, mine: false, delivered_by: null, delivered_by_name: null},
    {id: 'u1000.1', unit: 1, where: 'porter', holder: 934183219543552, holder_name: '<b>x', mine: false, delivered_by: null, delivered_by_name: null},
    {id: 'u1000.2', unit: 2, where: 'delivered', holder: null, holder_name: null, mine: false, delivered_by: 934183219543552, delivered_by_name: '<b>x'}];
  storyAnswer = response(200, named);
  await vm.runInContext('poll(generation)', ctx); await settle();
  const story = () => allText(el('story'));
  assert.match(story(), /\[Order No\. 414\] <b>x Delivery/);
  assert.match(story(), /Case 1: on the ground, free to take/);
  assert.match(story(), /Case 2: on <b>x's back \(<b>x\)/);
  assert.match(story(), /Case 3: delivered \(<b>x\)/);
  assert.match(story(), /<b>x at the destination \(ready\)/);
  assert.match(story(), /Ready 1 of 2/);
  assert.match(story(), /Finish rule finish alone/);
  assert.equal(tags(el('story')).some(t => t === 'b' || t === 'script'), false);
  // A failed story call keeps the last good view and says how old it is.
  storyAnswer = response(500, {});
  await vm.runInContext('poll(generation)', ctx); await settle();
  assert.match(el('storystatus').textContent, /stale: last good view \d+ s ago/);
  assert.match(story(), /\[Order No\. 414\] <b>x Delivery/);
  // An empty document, then the server's rule turning the section off.
  storyAnswer = response(200, JSON.parse(fs.readFileSync(__dirname + '/testdata/storystate/solo_no_order.json', 'utf8')));
  await vm.runInContext('poll(generation)', ctx); await settle();
  assert.equal(story(), 'No shared story order.');
  storyAnswer = response(403);
  await vm.runInContext('poll(generation)', ctx); await settle();
  assert.match(el('storystatus').textContent, /dashboard=off/);
  assert.equal(story(), '');
  // The job editor's view of the page: the token, the last data, a call on every update.
  assert.equal(vm.runInContext('OpenStrandDashboard.token()', ctx), 'secret-token');
  assert.equal(vm.runInContext('OpenStrandDashboard.data().name', ctx), '<script>name</script>');
  let heard = 0; vm.runInContext('OpenStrandDashboard.onData', ctx)(d => { heard = d.players.length; }); answer = response(200);
  await vm.runInContext('poll(generation)', ctx); assert.equal(heard, 1);
  answer = response(403); await vm.runInContext('poll(generation)', ctx);
  assert.equal(vm.runInContext('OpenStrandDashboard.token()', ctx), '');
  assert.equal(el('data').hidden, true); assert.equal(el('map').children.length, 0);
  assert.equal(el('jobs').children.length, 0);
  // An old in-flight answer cannot restore data after Disconnect.
  let resolve; pending.push(new Promise(r => { resolve = r; }));
  // fetch awaits this queued response before returning to poll.
  ctx.fetch = async (url, opts) => {requests.push({url, opts}); return pending.shift();};
  el('token').value = 'new-token'; el('connect').events.click(); el('disconnect').events.click();
  resolve(response(200)); await settle(); assert.equal(el('data').hidden, true);
  console.log('dashboard browser logic: polling, text safety, axes, access loss, disconnect race passed');
})().catch(e => { console.error(e); process.exitCode = 1; });

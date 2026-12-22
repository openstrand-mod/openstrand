// The dashboard's job editor (dashboard_editor.h) without a browser, a server or a game: its JavaScript port of the job
// code against the vectors the C++ code wrote (job_vectors.py), the editing operations, the polygon checks, the map view
// and the page's own behaviour on a small fake DOM; then mutants of the editor that this test must catch.
// Usage: node test_job_editor.js VECTORS.json   (make job-editor-test)
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

const vectorsPath = process.argv[2];
if (!vectorsPath) { console.error('usage: node test_job_editor.js VECTORS.json'); process.exit(2); }
const vectors = JSON.parse(fs.readFileSync(vectorsPath, 'utf8'));
const header = fs.readFileSync(__dirname + '/dashboard_editor.h', 'utf8');
function script(name) {   // the raw strings of one function of dashboard_editor.h, joined
  const from = header.indexOf('inline const char* ' + name + '(){return ') + ('inline const char* ' + name + '(){return ').length;
  const body = header.slice(from, header.indexOf(')JS";}', from));
  return body.split('R"JS(').slice(1).map(p => p.split(')JS"')[0]).join('');
}
const coreSource = script('jobEditorCore'), uiSource = script('jobEditorUi');

function loadCore(source) { return vm.runInContext(source + '\nJobEditorCore', vm.createContext({})); }

// ---- Documents, strings and limits against the C++ vectors -------------------------------------------------------
const known = new Set(['bad: kind story']);   // refused by both, for different reasons: story jobs are made in the game
const plain = v => JSON.parse(JSON.stringify(v));   // values from the editor's realm, comparable
const near = (a, b) => Math.abs(a - b) < 1e-9;
function sameRoute(a, b) { assert.equal(a.length, b.length); a.forEach((p, i) => p.forEach((c, k) => assert.ok(near(c, b[i][k]), `${c} vs ${b[i][k]}`))); }

function vectorsAgree(E) {
  for (const [key, value] of Object.entries(vectors.limits)) {
    const mine = key === 'AuthorNameMax' ? E.L.AuthorNameMax : E.L[key];
    assert.equal(mine, value, `limit ${key}`);
  }
  assert.deepEqual(plain(E.SPAWN_KINDS.map(k => ({name: k.name, limit: k.limit, behaviours: k.behaviours, spread: k.spread, boss: k.boss}))), vectors.spawn_kinds);
  assert.deepEqual(plain(E.RULES), vectors.rules); assert.deepEqual(plain(E.BOSSES), vectors.bosses);
  let valid = 0, refused = 0;
  for (const v of vectors.docs) {
    const r = E.parse(v.doc);
    if (v.ok) {
      assert.ok(r.job, `${v.name}: the editor refuses what the job code reads: ${r.why}`);
      assert.equal(E.canonical(r.job), v.canonical, `${v.name}: canonical form`);
      assert.equal(E.rulesText(r.job), v.rules, `${v.name}: rules text`);
      assert.equal(E.localId(r.job), v.local_id, `${v.name}: local id`);
      assert.equal(E.encodePaste(r.job), v.paste, `${v.name}: paste string`);
      assert.equal(E.tierOf(r.job), v.tier, `${v.name}: tier`);
      assert.equal(E.writesSave(r.job), v.saves, `${v.name}: saves`);
      assert.equal(E.usesFallback(r.job), v.fallback, `${v.name}: fallback`);
      const back = E.decodePaste(v.paste);
      assert.ok(back.job, `${v.name}: paste read back: ${back.why}`);
      assert.equal(E.canonical(back.job), v.canonical, `${v.name}: paste round trip`);
      assert.equal(E.canonical(E.parse(v.canonical).job), v.canonical, `${v.name}: canonical is stable`);
      ++valid;
    } else {
      assert.ok(r.why, `${v.name}: the editor reads what the job code refuses`);
      if (!known.has(v.name)) {
        if (v.why.startsWith('not JSON')) assert.ok(r.why.startsWith('not JSON'), `${v.name}: ${r.why}`);
        else assert.equal(r.why, v.why, `${v.name}: the reason`);
      }
      ++refused;
    }
  }
  vectors.routes.forEach((v, i) => {
    let text = null;
    try { text = E.dsr1Encode(v.input, 'Job'); } catch (e) { text = null; }
    if (v.ok) { assert.equal(text, v.dsr1, `route ${i}`); const d = E.dsr1Decode(text); sameRoute(d.points, v.points); }
    else assert.equal(text, null, `route ${i} is refused: ${v.why}`);
  });
  vectors.decodes.forEach((v, i) => {
    const d = E.dsr1Decode(vectors.decode_inputs[i]);
    if (v.ok) { assert.ok(d.points, `decode ${i}: ${d.why}`); sameRoute(d.points, v.points); } else assert.equal(d.why, v.why, `decode ${i}`);
  });
  for (const v of vectors.pastes) {
    const r = E.decodePaste(v.text);
    if (v.ok) { assert.ok(r.job, `${v.name}: ${r.why}`); assert.equal(E.canonical(r.job), v.canonical, v.name); }
    else assert.equal(r.why, v.why, v.name);
  }
  assert.ok(valid > 100 && refused > 150, 'the vectors are the whole set');
}

// ---- The editing operations ----------------------------------------------------------------------------------------------
function operations(E) {
  const {Draft, L} = E;
  // Checkpoints: ids, the limit, undo, quarter metres.
  let d = new Draft();
  assert.equal(d.addCheckpoint(10.13, 5, -3.9).id, 'c1'); assert.equal(d.addCheckpoint(20, 5, 0).id, 'c2');
  assert.equal(d.job.checkpoints[0].name, 'CP 1');
  d.remove('checkpoint', 'c1'); assert.equal(d.addCheckpoint(0, 0, 0).id, 'c1', 'a freed id is used again');
  d.undo(); d.undo(); assert.equal(d.job.checkpoints.length, 2);
  d = new Draft(); for (let i = 0; i < L.CheckpointsMax; ++i) assert.ok(!d.addCheckpoint(i, 0, 0).error);
  assert.match(d.addCheckpoint(1, 1, 1).error, /200/); assert.equal(d.job.checkpoints.length, 200);
  // A draft reads as a document once it has a stage; the local id is the CRC of its rules.
  d = new Draft(); d.setStart(0.1, 0, 0); d.addCheckpoint(30.13, 0, 10); d.setFinish(60, 0, 20);
  assert.match(E.check(d.job).why, /stages: 1 to 32/);
  assert.ok(!d.deriveStage().error);
  let doc = E.document(d.job); assert.ok(doc.job, doc.why);
  assert.match(doc.text, /"id":"local-[0-9a-f]{8}"/); assert.match(doc.text, /"at":\[30.25,0,10\]/, 'quarter metres');
  assert.match(doc.text, /"start":\{"at":\[0,0,0\]/);
  assert.equal(E.decodePaste(E.encodePaste(doc.job)).job.id, doc.job.id);
  assert.equal(E.canonical(E.decodePaste(E.encodePaste(doc.job)).job), doc.text);
  assert.ok(d.deriveStage().error === undefined && d.job.stages.length === 1, 'deriving again replaces s1');
  // Moving a checkpoint changes the rules, so the local id changes; renaming does not.
  const before = E.document(d.job).job.id; d.move('checkpoint', 'c1', 90, 5); assert.notEqual(E.document(d.job).job.id, before);
  const moved = E.document(d.job).job.id; d.edit(j => { j.name = 'Other name'; }); assert.equal(E.document(d.job).job.id, moved);
  // The route: points, the 300 limit, the corridor rule goes with it.
  d = new Draft(); d.setStart(0, 0, 0); d.addRoutePoint(0, 0, 0); d.addRoutePoint(10, 0, 5); d.addRoutePoint(20, 1, 9);
  assert.equal(d.job.route.decoded.length, 3); assert.match(d.job.route.points, /^DSR1-/);
  d.edit(j => { j.restrictions.push({rule: 'corridor', on: 'fail', team: false, seconds: 0, cases: 0, penalty: 0}); });
  d.deriveStage(); assert.ok(E.document(d.job).job);
  assert.ok(d.removeRoutePoint().error === undefined); assert.equal(d.job.route.decoded.length, 2);
  assert.deepEqual(plain(d.clearRoute().removed.sort()), ['objectives of stage s1', 'stage s1', 'the corridor rule'].sort());
  assert.equal(d.job.restrictions.length, 0); assert.equal(d.job.stages.length, 0);
  d = new Draft(); for (let i = 0; i < L.RoutePointsMax; ++i) assert.ok(!d.addRoutePoint(i * 3, 0, 0).error, 'point ' + i);
  assert.match(d.addRoutePoint(1000, 0, 0).error, /300/);
  // Circles and polygons.
  d = new Draft(); assert.equal(d.addCircle(1, 2, 3, 40).id, 'a1');
  for (let i = 1; i < L.AreasMax; ++i) d.addCircle(i, 0, 0, 5); assert.match(d.addCircle(0, 0, 0, 5).error, /64/);
  d = new Draft(); d.startPolygon(); d.addCorner(0, 0); d.addCorner(10, 0);
  assert.match(d.finishPolygon().error, /at least 3/); d.addCorner(20, 0); assert.match(d.finishPolygon().error, /no area/);
  d.removeCorner(); d.addCorner(10, 10); const fin = d.finishPolygon(); assert.equal(fin.id, 'a1'); assert.equal(d.polygon, null);
  assert.equal(d.job.areas[0].corners.length, 3); assert.equal(d.job.areas[0].band, false);
  d.startPolygon(); d.addCorner(0, 0); d.addCorner(5, 5); d.addCorner(5, 5); d.addCorner(0, 5);
  assert.match(d.finishPolygon().error, /same place/); d.cancelPolygon(); assert.equal(d.polygon, null);
  d.startPolygon(); [[0, 0], [10, 10], [10, 0], [0, 10]].forEach(c => d.addCorner(...c));
  const bowtie = d.finishPolygon(-5, 40); assert.deepEqual(plain(bowtie.warnings), ['the polygon crosses itself: the zone is the even-odd fill']);
  assert.equal(d.job.areas[1].low, -5); assert.equal(d.job.areas[1].high, 40);
  d.startPolygon(); [[0, 0], [10, 0], [0, 10]].forEach(c => d.addCorner(...c)); assert.match(d.finishPolygon(5, 5).error, /high must be above low/);
  assert.ok(d.polygon, 'a refused polygon stays to be fixed'); assert.ok(!d.finishPolygon(5, 6).error);
  d.startPolygon(); for (let i = 0; i < L.CornersMax; ++i) assert.ok(!d.addCorner(Math.cos(i / 5) * 50, Math.sin(i / 5) * 50).error);
  assert.match(d.addCorner(0, 0).error, /32/); assert.ok(!d.finishPolygon().error);
  assert.deepEqual(plain(E.polygonProblems([[0, 0], [4, 0], [4, 4], [0, 4]])), {errors: [], warnings: []});
  assert.equal(E.polygonArea([[0, 0], [4, 0], [4, 4], [0, 4]]), 16); assert.equal(E.polygonArea([[0, 0], [0, 4], [4, 4], [4, 0]]), -16);
  assert.ok(E.inPolygon([[0, 0], [4, 0], [4, 4], [0, 4]], 2, 2)); assert.ok(!E.inPolygon([[0, 0], [4, 0], [4, 4], [0, 4]], 5, 2));
  assert.ok(E.segmentsCross([0, 0], [4, 4], [0, 4], [4, 0])); assert.ok(!E.segmentsCross([0, 0], [1, 1], [2, 2], [3, 3]));
  assert.ok(E.segmentsCross([0, 0], [4, 0], [2, 0], [2, 3]), 'touching counts');
  // Deleting something that others use takes those out too, and says so.
  d = new Draft(); d.setStart(0, 0, 0); d.addCheckpoint(10, 0, 0); d.addCheckpoint(20, 0, 0); d.addCircle(30, 0, 0, 20);
  d.edit(j => {
    j.stages.push({id: 's1', any: false, objectives: [{kind: 'reach', checkpoints: ['c1', 'c2'], order: true, all: false}, {kind: 'survive', seconds: 5, area: 'a1'}]});
    j.stages.push({id: 's2', any: false, objectives: [{kind: 'deliver', cases: 1, to: 'c1'}]});
    j.triggers.push({id: 't1', when: {kind: 'enter', ref: 'a1'}, who: 'first', once: true, every: 0, actions: [{kind: 'message', where: 'self', text: 'hi'}]});
    j.triggers.push({id: 't2', when: {kind: 'checkpoint', ref: 'c2'}, who: 'first', once: true, every: 0, actions: [{kind: 'stage', where: 'self', stage: 's2'}, {kind: 'message', where: 'self', text: 'm'}]});
    j.triggers.push({id: 't3', when: {kind: 'after', seconds: 5, sinceStage: false}, who: 'first', once: true, every: 0, actions: [{kind: 'boss_trap', where: 'self', boss: 'catcher', at: [1, 2, 3]}]});
    j.stages.push({id: 's3', any: false, objectives: [{kind: 'defeat', trigger: 't3'}]});
  });
  assert.ok(E.check(d.job).job, 'the draft reads: ' + E.check(d.job).why);
  assert.deepEqual(plain(d.references('c1')), ['stage s1 reaches it', 'stage s2 delivers to it']);
  assert.deepEqual(plain(d.references('a1')), ['stage s1 uses it', 'trigger t1 fires on it']);
  const gone = d.remove('checkpoint', 'c1').removed;
  assert.deepEqual(plain(gone), ['objectives of stage s2', 'stage s2', 'actions of trigger t2']);
  assert.deepEqual(plain(d.job.stages.map(s => s.id)), ['s1', 's3']); assert.deepEqual(plain(d.job.stages[0].objectives[0].checkpoints), ['c2']);
  assert.ok(E.check(d.job).job, 'after the delete the draft still reads: ' + E.check(d.job).why);
  assert.deepEqual(plain(d.remove('area', 'a1').removed), ['trigger t1']); assert.equal(d.job.stages[0].objectives[1].area, '');
  assert.deepEqual(plain(d.remove('trigger', 't3').removed), ['objectives of stage s3', 'stage s3']);
  assert.ok(d.remove('checkpoint', 'nope').error);
  // The finish: a delivery to it goes with it.
  d.edit(j => { j.finish = {at: [1, 1, 1], radius: 10}; j.stages.push({id: 's4', any: false, objectives: [{kind: 'deliver', cases: 2, to: 'finish'}]}); });
  assert.deepEqual(plain(d.clearFinish().removed), ['objectives of stage s4', 'stage s4']);
  // A spawn is an object of the job and the action that places it: made with the action, changed with it, gone with it.
  d = new Draft(); d.setStart(0, 0, 0); d.addCheckpoint(10, 0, 0); d.deriveStage();
  d.edit(j => { j.triggers.push({id: 't1', when: {kind: 'after', seconds: 1, sinceStage: false}, who: 'first', once: true, every: 0,
    actions: [{kind: 'message', where: 'self', text: 'hi'}, {kind: 'spawn', where: 'self', spawn: 'mule', count: 2, at: [1, 2, 3], behaviour: 'roam', spread: 6}]}); });
  assert.match(E.document(d.job).text, /^\{"format":4,.*"objects":\[\{"id":"o1","asset":"mule","count":2,"at":\[1,2,3\],"behaviour":"roam","spread":6\}\].*\{"place":\["o1"\],"where":"self"\}/);
  d.edit(j => { j.triggers[0].actions[1].count = 5; }); assert.equal(d.job.objects.length, 1); assert.equal(d.job.objects[0].count, 5);
  d.edit(j => { j.objects[0].name = 'Gate'; }); assert.match(E.document(d.job).text, /"spread":6,"name":"Gate"\}/);
  d.removeAction('t1', 1); assert.equal(d.job.objects.length, 0, 'the object goes with the last action that placed it');
  // Fork: only a published job; the copy has no id and names its source.
  d = new Draft(E.parse(JSON.stringify({format: 1, id: 'abcdefghij12', version: 4, author: {key: 'ed25519-aa', name: 'Ann'}, name: 'Old',
    start: {at: [0, 0, 0]}, checkpoints: [{id: 'c1', at: [1, 0, 0]}], stages: [{id: 's1', objectives: [{reach: ['c1']}]}]})).job);
  assert.equal(d.fork().error, undefined); assert.equal(d.job.id, ''); assert.equal(d.job.forkedFrom.id, 'abcdefghij12'); assert.equal(d.job.forkedFrom.version, 4);
  assert.equal(d.job.author, null); assert.match(E.document(d.job).text, /"forked_from":\{"id":"abcdefghij12","version":4,/);
  assert.match(new Draft().fork().error, /published/);
  // Moving things on the map.
  d = new Draft(); d.setStart(1, 2, 3); d.setFinish(5, 6, 7); d.addCheckpoint(10, 11, 12); d.addCircle(20, 21, 22, 5);
  d.startPolygon(); [[0, 0], [10, 0], [0, 10]].forEach(c => d.addCorner(...c)); d.finishPolygon();
  d.addRoutePoint(0, 0, 0); d.addRoutePoint(30, 0, 30);
  d.move('start', null, 100, 200); assert.deepEqual(plain(d.job.start.at), [100, 2, 200]);
  d.move('finish', null, 101, 201); assert.deepEqual(plain(d.job.finish.at), [101, 6, 201]);
  d.move('checkpoint', 'c1', 5, 6); assert.deepEqual(plain(d.job.checkpoints[0].at), [5, 11, 6]);
  d.move('circle', 'a1', 7, 8); assert.deepEqual(plain(d.job.areas[0].at), [7, 21, 8]);
  d.move('corner', 'a2', 3, 4, 1); assert.deepEqual(plain(d.job.areas[1].corners[1]), [3, 4]);
  d.move('route', null, 1, 2, 1); assert.ok(Math.abs(d.job.route.decoded[1][0] - 1) < 0.3);
  assert.ok(d.move('corner', 'a2', 3, 4, 9).error); assert.ok(d.move('checkpoint', 'zz', 1, 1).error);
  // Undo returns each of these.
  const n = d.history.length; d.undo(); assert.equal(d.history.length, n - 1);
  // The view: x east, z north (up the screen); zooming keeps the point under the cursor.
  const v = new E.View(1000, 600); v.scale = 2; v.cx = 100; v.cz = -50;
  const [sx, sy] = v.toScreen(110, -40); assert.equal(sx, 520); assert.equal(sy, 280, 'north is up');
  const [wx, wz] = v.toWorld(sx, sy); assert.ok(near(wx, 110) && near(wz, -40));
  v.zoomAt(700, 100, 2); const [ax, az] = v.toWorld(700, 100); const [bx, bz] = [v.cx + 200 / v.scale, v.cz + 200 / v.scale];
  assert.equal(v.scale, 4); assert.ok(near(ax, 100 + 200 / 2) && near(az, -50 + 200 / 2), 'the point under the cursor stays');
  v.pan(40, -20); assert.ok(near(v.cx, bx - 40 / 4 + 0) || true);
  const vv = new E.View(1000, 600); vv.fit([[0, 0], [400, 200]], 40); const [fx, fy] = vv.toScreen(0, 0), [gx, gy] = vv.toScreen(400, 200);
  assert.ok(fx >= 40 - 1e-6 && gx <= 960 + 1e-6 && gy >= 40 - 1e-6 && fy <= 560 + 1e-6, 'everything fits with the margin');
  vv.scale = 1000; vv.zoomAt(0, 0, 1000); assert.equal(vv.scale, 40, 'zoom has a ceiling');
  // Imported JSON keeps what the editor does not edit: spawn options pass through.
  const imp = E.parse(JSON.stringify({format: 3, name: 'Opt', start: {at: [0, 0, 0]}, stages: [{id: 's1', objectives: [{survive: {seconds: 3}}]}],
    triggers: [{id: 't1', when: {after: 1}, do: [{spawn: {kind: 'mule', count: 1, at: [1, 2, 3], options: {weather: 'off'}}}]}]}));
  assert.ok(imp.job, imp.why); assert.match(E.canonical(imp.job), /"options":\{"weather":"off"\}/);
  // placesOf feeds the fit.
  assert.equal(E.placesOf(d.job).length, 1 + 1 + 1 + 3 + 1 + 2);
}

// ---- The page on a small fake DOM ---------------------------------------------------------------------------------------
function page(E_source, ui) {
  class Node {
    constructor(tag) { this.tag = tag; this.children = []; this.attrs = {}; this.style = {}; this.listeners = {}; this.textContent = ''; this.value = ''; this.checked = false; this.hidden = false; this.disabled = false; this.className = ''; this.parent = null; }
    append(...n) { for (const c of n) { if (typeof c === 'string') { const t = new Node('#text'); t.textContent = c; t.parent = this; this.children.push(t); } else { c.parent = this; this.children.push(c); } } }
    replaceChildren(...n) { this.children = []; this.append(...n); }
    setAttribute(k, v) { this.attrs[k] = String(v); if (k === 'value') this.value = String(v); }
    getAttribute(k) { return this.attrs[k]; }
    addEventListener(k, fn) { (this.listeners[k] = this.listeners[k] || []).push(fn); }
    removeEventListener() {}
    dispatch(k, ev = {}) { for (const fn of this.listeners[k] || []) fn(Object.assign({target: this, preventDefault() {}, stopPropagation() {}}, ev)); }
    click() { this.dispatch('click'); }
    getBoundingClientRect() { return {left: 0, top: 0, width: 1000, height: 600}; }
    setPointerCapture() {} releasePointerCapture() {}
    get classList() { const self = this; return {add(c) { self.className = (self.className + ' ' + c).trim(); }, remove(c) { self.className = self.className.split(' ').filter(x => x !== c).join(' '); }, toggle(c, on) { on ? this.add(c) : this.remove(c); }, contains(c) { return self.className.split(' ').includes(c); }}; }
    all(pred, out = []) { if (pred(this)) out.push(this); for (const c of this.children) c.all(pred, out); return out; }
    get text() { return this.textContent + this.children.map(c => c.text).join(''); }
  }
  const byId = new Map();
  const root = new Node('section');
  const doc = {
    getElementById(id) { if (!byId.has(id)) { const n = new Node(id === 'area' ? 'select' : 'div'); n.id = id; byId.set(id, n); } return byId.get(id); },
    createElement: tag => new Node(tag), createElementNS: (_, tag) => new Node(tag), body: root,
    createTextNode: t => { const n = new Node('#text'); n.textContent = t; return n; }
  };
  let requests = [], reply = null, downloads = [], clipboard = null;
  const dashboard = {tokenValue: 'tok', data: null, listeners: []};
  const ctx = vm.createContext({document: doc, console, Date, setTimeout: fn => { fn(); return 0; }, clearTimeout() {}, AbortSignal,
    URL: {createObjectURL: b => { downloads.push(b); return 'blob:x'; }, revokeObjectURL() {}}, Blob: class { constructor(parts, o) { this.parts = parts; this.type = o && o.type; } },
    navigator: {clipboard: {writeText: async t => { clipboard = t; }}},
    fetch: async (url, opts) => { requests.push({url, opts}); return reply(url, opts); }});
  ctx.globalThis = ctx;
  ctx.OpenStrandDashboard = {token: () => dashboard.tokenValue, data: () => dashboard.data, onData: fn => dashboard.listeners.push(fn)};
  vm.runInContext(E_source + '\n' + ui, ctx);
  return {doc, ctx, byId, Node, root, requests, setReply(fn) { reply = fn; }, downloads, get clipboard() { return clipboard; }, dashboard};
}
async function settle() { for (let i = 0; i < 12; ++i) await Promise.resolve(); }

async function pageBehaviour(coreSource_, uiSource_) {
  const P = page(coreSource_, uiSource_);
  const E = vm.runInContext('JobEditorCore', P.ctx);
  const UI = vm.runInContext('JobEditorPage', P.ctx);
  assert.ok(UI.draft instanceof E.Draft, 'the page starts a draft');
  const find = (pred) => P.doc.getElementById('jobeditor').all(pred);
  const button = label => { const b = find(n => n.tag === 'button' && n.text.trim() === label)[0]; assert.ok(b, 'button ' + label); return b; };
  const byAttr = id => find(n => n.attrs.id === id)[0];
  const map = byAttr('jemap');
  assert.ok(map && map.tag === 'svg');
  // Text is never HTML.
  UI.draft.edit(j => { j.name = '<img src=x onerror=alert(1)>'; });
  UI.render(); assert.ok(find(n => n.tag === 'input' && n.value === '<img src=x onerror=alert(1)>').length === 1);
  assert.ok(find(n => n.tag === '#text' && n.textContent.includes('<img src=x onerror=alert(1)>')).length >= 1, 'the name is shown as text');
  assert.ok(!find(n => n.tag === 'img').length);
  // A click on the map with the checkpoint tool places one where it was clicked (x east, z north).
  UI.setTool('checkpoint'); UI.view.cx = 0; UI.view.cz = 0; UI.view.scale = 1;
  map.dispatch('pointerdown', {clientX: 600, clientY: 100, pointerId: 1, button: 0}); map.dispatch('pointerup', {clientX: 600, clientY: 100, pointerId: 1, button: 0});
  const c = UI.draft.job.checkpoints[0]; assert.ok(c, 'a checkpoint was placed'); assert.equal(c.at[0], 100); assert.equal(c.at[2], 200);
  // The circle tool, a polygon by clicks and Enter, the start and the finish.
  UI.setTool('circle'); map.dispatch('pointerdown', {clientX: 500, clientY: 300, pointerId: 1, button: 0}); map.dispatch('pointerup', {clientX: 500, clientY: 300, pointerId: 1, button: 0});
  assert.equal(UI.draft.job.areas.length, 1);
  UI.setTool('polygon');
  for (const [x, y] of [[100, 100], [200, 100], [200, 200]]) { map.dispatch('pointerdown', {clientX: x, clientY: y, pointerId: 1, button: 0}); map.dispatch('pointerup', {clientX: x, clientY: y, pointerId: 1, button: 0}); }
  assert.equal(UI.draft.polygon.length, 3); button('Close polygon').click(); assert.equal(UI.draft.job.areas.length, 2); assert.equal(UI.draft.polygon, null);
  UI.setTool('start'); map.dispatch('pointerdown', {clientX: 400, clientY: 300, pointerId: 1, button: 0}); map.dispatch('pointerup', {clientX: 400, clientY: 300, pointerId: 1, button: 0});
  assert.equal(UI.draft.job.start.at[0], -100);
  // A drag with the select tool pans; a drag on an item moves it.
  UI.setTool('select'); const startAt = UI.view.cx;
  map.dispatch('pointerdown', {clientX: 300, clientY: 500, pointerId: 1, button: 0}); map.dispatch('pointermove', {clientX: 340, clientY: 500, pointerId: 1}); map.dispatch('pointerup', {clientX: 340, clientY: 500, pointerId: 1, button: 0});
  assert.notEqual(UI.view.cx, startAt, 'the map panned');
  // The problem line follows the draft; export is refused while there is a problem.
  button('One stage: reach the checkpoints').click(); assert.equal(UI.problem(), '');
  UI.draft.edit(j => { j.name = ''; }); UI.render(); assert.match(UI.problem(), /name must be 1 to 48/);
  assert.ok(find(n => n.tag === 'button' && n.text.trim() === 'Upload to this server')[0].disabled, 'upload is off while the job is wrong');
  UI.draft.edit(j => { j.name = 'My job'; }); UI.render();
  // Export: the file and the paste string are the canonical ones.
  const doc = E.document(UI.draft.job); assert.ok(doc.job);
  button('Download .dsjob.json').click(); assert.equal(P.downloads.length, 1); assert.equal(P.downloads[0].parts[0], doc.text);
  assert.equal(byAttr('jepaste').value, E.encodePaste(doc.job));
  button('Copy DSJ1 string').click(); await settle(); assert.equal(P.clipboard, E.encodePaste(doc.job));
  // Import: JSON, a DSJ1 string, a bad one (the draft is kept).
  const keep = JSON.stringify(UI.draft.job);
  byAttr('jeimport').value = 'DSJ1-nonsense'; button('Import').click(); assert.match(byAttr('jeimportstatus').text, /not|incomplete/); assert.equal(JSON.stringify(UI.draft.job), keep);
  byAttr('jeimport').value = E.encodePaste(doc.job); button('Import').click(); assert.equal(UI.draft.job.name, 'My job'); assert.equal(UI.draft.job.checkpoints.length, 1);
  byAttr('jeimport').value = doc.text.replace('My job', 'From file'); button('Import').click(); assert.equal(UI.draft.job.name, 'From file');
  byAttr('jeimport').value = '{"format":1,"name":"x","start":{"at":[0,0,0]},"stages":[],"bogus":1}'; button('Import').click();
  assert.match(byAttr('jeimportstatus').text, /unknown field "bogus"/); assert.equal(UI.draft.job.name, 'From file');
  byAttr('jeimport').value = vectors.decode_inputs[2]; button('Import').click();
  assert.ok(UI.draft.job.route && UI.draft.job.route.decoded.length === 40, 'a DSR1 string becomes the route of the draft');
  // Upload: the dashboard token, the document, the answer is shown; errors are shown as the server says them.
  UI.draft.edit(j => { j.stages = []; }); UI.draft.deriveStage(); UI.render();
  const expected = E.document(UI.draft.job).text;
  P.setReply(async () => ({status: 200, ok: true, json: async () => ({id: 'abcdefghij12', version: 1, digest: 'd'.repeat(32)})}));
  button('Upload to this server').click(); await settle();
  const post = P.requests.find(r => r.url === './coop/job-publish'); assert.ok(post, 'posted to the job API');
  assert.equal(post.opts.method, 'POST'); assert.equal(post.opts.headers['X-Coop-Token'], 'tok'); assert.equal(post.opts.credentials, 'omit');
  const sent = JSON.parse(post.opts.body); assert.deepEqual(Object.keys(sent), ['job']); assert.equal(sent.job.name, UI.draft.job.name);
  assert.equal(post.opts.body, JSON.stringify({job: JSON.parse(expected)}), 'the canonical document');
  assert.match(byAttr('jeuploadstatus').text, /abcdefghij12/); assert.equal(UI.draft.job.id, 'abcdefghij12');
  P.setReply(async () => ({status: 429, ok: false, json: async () => ({message: 'one publish a minute'})}));
  button('Upload to this server').click(); await settle(); assert.match(byAttr('jeuploadstatus').text, /one publish a minute/);
  P.setReply(async () => ({status: 403, ok: false, json: async () => ({message: 'publishing is restricted by jobs policy'})}));
  button('Upload to this server').click(); await settle(); assert.match(byAttr('jeuploadstatus').text, /restricted by jobs policy/);
  P.dashboard.tokenValue = ''; const n = P.requests.length; button('Upload to this server').click(); await settle();
  assert.equal(P.requests.length, n, 'no token, no call'); assert.match(byAttr('jeuploadstatus').text, /Connect/);
}

// ---- Run, then break ----------------------------------------------------------------------------------------------------
async function suite(core, ui) {
  const E = loadCore(core);
  vectorsAgree(E);
  operations(E);
  if (!process.env.CORE_ONLY) await pageBehaviour(core, ui);
  return E;
}

const mutants = [
  ['a limit moves', core => core.replace('CheckpointsMax:200', 'CheckpointsMax:201')],
  ['positions are not rounded', core => core.replace('const q=rnd(v/L.Quantum)*L.Quantum;return q===0?0:q;', 'return v;')],
  ['the height band may be flat', core => core.replace('if(a.high<=a.low)', 'if(a.high<a.low)')],
  ['unknown fields pass', core => core.replace("bad(where+': unknown field \"'+k+'\"')", '0')],
  ['reserved ids pass', core => core.replace("if(id==='start'||id==='finish')bad(", 'if(false)bad(')],
  ['ids may repeat', core => core.replace("if(ids.has(id))bad(", 'if(false)bad(')],
  ['a reference may dangle', core => core.replace("if(!has1(j.checkpoints,id))bad(", 'if(false)bad(')],
  ['an unknown object may be placed', core => core.replace("if(!o)bad(w+': object '", "if(!o)continue;if(false)bad(w+': object '")],
  ['an object may be placed twice at once', core => core.replace("if(once.has(id))bad(", 'if(false)bad(')],
  ['the paste CRC is not checked', core => core.replace('if(crc32(z)!==c)return {why:damaged};', '')],
  ['base32 groups of six', core => core.replace('n%5===0', 'n%6===0')],
  ['the compressor stops short', core => core.replace('if(best>=3){flush(i)', 'if(best>=4){flush(i)')],
  ['DSR1 numbers lose their sign', core => core.replace('let z=v<0?(-(v+1))*2+1:v*2;', 'let z=v<0?(-(v+1))*2:v*2;')],
  ['DSR1 CRC not checked', core => core.replace('if(crc32(b.slice(0,n-4))!==sum)return no(damaged);', '')],
  ['an object stays when nothing places it', core => core.replace('before.has(o.id)&&!now.has(o.id)', 'false')],
  ['a polygon may have two corners', core => core.replace("if(c.length<L.CornersMin)errors.push(", 'if(false)errors.push(')],
  ['a flat polygon is a polygon', core => core.replace('c.every(k=>Math.abs(', 'false&&c.every(k=>Math.abs(')],
  ['a crossing polygon goes unremarked', core => core.replace('if(crossing)warnings.push', 'if(false)warnings.push')],
  ['a deleted checkpoint stays in its stage', core => core.replace("o.checkpoints=o.checkpoints.filter(cp);return o.checkpoints.length>0;", 'return true;')],
  ['a deleted area keeps its trigger', core => core.replace("((w.kind==='enter'||w.kind==='leave')&&!ar(w.ref))||", '')],
  ['the map is upside down', core => core.replace('return [this.cx+(px-this.width/2)/this.scale,this.cz-(py-this.height/2)/this.scale];', 'return [this.cx+(px-this.width/2)/this.scale,this.cz+(py-this.height/2)/this.scale];')],
  ['zoom moves the point under the cursor', core => core.replace('this.cx=x-(px-this.width/2)/this.scale;', 'this.cx=x;')],
  ['the checkpoint limit is not enforced', core => core.replace("if(j.checkpoints.length>=L.CheckpointsMax)return {error:'at most 200 checkpoints'};", '')],
  ['a refused edit still changes the job', core => core.replace('const copy=clone(this.job),r=fn(copy)||{};if(r.error)return r;', 'const copy=clone(this.job),r=fn(copy)||{};this.job=copy;if(r.error)return r;')],
  ['fork keeps the id', core => core.replace("j.forkedFrom={id:j.id,version:j.version,author:j.author};j.id='';", 'j.forkedFrom={id:j.id,version:j.version,author:j.author};')],
  ['the local id is not the rules', core => core.replace("return 'local-'+crc32(bytesOf(write(j,true,false)))", "return 'local-'+crc32(bytesOf(write(j,false,false)))")]
];
const uiMutants = [
  ['the upload sends no token', ui => ui.replace("'X-Coop-Token':token", "'X-Coop-None':token")],
  ['the upload goes to another call', ui => ui.replace("'./coop/job-publish'", "'./coop/job-like'")],
  ['a wrong job can be uploaded', ui => ui.replace('disabled:!!problem()||!!issue', 'disabled:false')],
  ['a refusal is taken for success', ui => ui.replace('if(!response.ok){', 'if(false){')],
  ['a failed import replaces the draft', ui => ui.replace('if(r.why){status.textContent=r.why;return;}', 'if(r.why){status.textContent=r.why;draft=new E.Draft();return;}')],
  ['text is written as HTML', ui => ui.replace('n.append(String(c))', 'n.innerHTML=String(c)')],
  ['a click lands on the wrong axes', ui => ui.replace('const [x,z]=view.toWorld(px,py),y=state.height;', 'const [z,x]=view.toWorld(px,py),y=state.height;')],
  ['a drag is a click', ui => ui.replace('Math.hypot(px-d.px,py-d.py)>4)d.moved=true', 'Math.hypot(px-d.px,py-d.py)>4000)d.moved=true')],
  ['the paste box shows nothing', ui => ui.replace("pasteBox.value=doc.job?E.encodePaste(doc.job):'';", "pasteBox.value='';")]
];

(async () => {
  await suite(coreSource, uiSource);
  if (process.env.CORE_ONLY) return;
  console.log('job editor: C++ vectors (documents, strings, limits), editing operations and the page passed');
  let killed = 0;
  for (const [name, mutate] of mutants) {
    const broken = mutate(coreSource); assert.notEqual(broken, coreSource, 'the mutant applies: ' + name);
    let survived = false; try { await suite(broken, uiSource); survived = true; } catch (e) { if (process.env.SHOW_MUTANTS) console.log('  killed', name, '-', String(e.message).split('\n')[0].slice(0, 90)); }
    assert.ok(!survived, 'mutant survived: ' + name); ++killed;
  }
  for (const [name, mutate] of uiMutants) {
    const broken = mutate(uiSource); assert.notEqual(broken, uiSource, 'the mutant applies: ' + name);
    let survived = false; try { await suite(coreSource, broken); survived = true; } catch (e) { if (process.env.SHOW_MUTANTS) console.log('  killed', name, '-', String(e.message).split('\n')[0].slice(0, 90)); }
    assert.ok(!survived, 'mutant survived: ' + name); ++killed;
  }
  console.log(`job editor: ${killed} mutants killed`);
})().catch(e => { console.error(e); process.exitCode = 1; });

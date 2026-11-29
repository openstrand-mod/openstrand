'use strict';
// Exercise the served page without a browser: host text stays text, expired rows and fetch failures disappear.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
class Element {
  constructor() { this.children = []; this.textContent = ''; this.disabled = false; }
  get childElementCount() { return this.children.length; }
  append(child) { this.children.push(child); }
  replaceChildren(fragment) { this.children = fragment ? fragment.children.splice(0) : []; }
  addEventListener(_name, action) { this.action = action; }
  set innerHTML(_value) { throw new Error('Host content must never become HTML'); }
}
async function main() {
  const elements = Object.fromEntries(['status', 'refresh', 'servers'].map(name => [name, new Element()]));
  let next = {format: 1, time: 100, servers: [
    {name: '<img src=x onerror=alert(1)>', region: 'Test', preset: 'public', version: 'test', players: 2,
      capacity: 16, address: '127.0.0.1', port: 49100, prefix: 'group', expires_at: 110},
    {name: 'Expired', expires_at: 100}
  ]};
  let timer;
  const context = {
    document: {getElementById: name => elements[name], createElement: () => new Element(), createDocumentFragment: () => new Element()},
    fetch: async (path, options) => {
      assert.equal(path, '/v1/servers'); assert.equal(options.cache, 'no-store');
      if (next instanceof Error) throw next;
      return {ok: true, json: async () => next};
    },
    AbortSignal, setInterval: (callback, interval) => { assert.equal(interval, 60000); timer = callback; }
  };
  vm.runInNewContext(fs.readFileSync(__dirname + '/site/app.js', 'utf8'), context);
  await new Promise(setImmediate);
  assert.equal(elements.servers.children.length, 1);
  assert.equal(elements.servers.children[0].children[0].textContent, '<img src=x onerror=alert(1)>');
  assert.equal(elements.servers.children[0].children[5].textContent, 'http://127.0.0.1:49100/group');
  assert.match(elements.status.textContent, /^1 servers/);
  assert.equal(elements.refresh.disabled, false);
  next = new Error('offline'); await timer();
  assert.equal(elements.servers.children.length, 0);
  assert.match(elements.status.textContent, /could not be read/);
  next = {format: 2, servers: []}; await elements.refresh.action();
  assert.match(elements.status.textContent, /could not be read/);
  console.log('directory site tests passed');
}
main().catch(error => { console.error(error); process.exitCode = 1; });

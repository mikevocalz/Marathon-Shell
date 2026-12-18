'use strict';
const assert = require('node:assert/strict');
const {test} = require('node:test');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

// Exercise Expo's published JS, replacing only the platform registry. The R1
// image must supply its own protected native provider before saves can work.
async function load(native) {
  const context = vm.createContext({});
  const root = path.dirname(require.resolve('expo-secure-store'));
  function source(name) {
    return new vm.SourceTextModule(fs.readFileSync(path.join(root, name + '.js'), 'utf8'), {context});
  }
  const expo = new vm.SyntheticModule(['requireNativeModule'], function () {
    this.setExport('requireNativeModule', name => {
      assert.equal(name, 'ExpoSecureStore');
      if (!native) throw new Error('unregistered');
      return native;
    });
  }, {context});
  const api = source('SecureStore');
  await api.link(name => {
    if (name === './ExpoSecureStore') return source('ExpoSecureStore');
    if (name === 'expo') return expo;
    throw new Error('Unexpected dependency ' + name);
  });
  let failed = false;
  try { await api.evaluate(); } catch (e) {
    if (native) throw e;
    failed = true;
  }
  const module = {exports:{}};
  const run = vm.compileFunction(fs.readFileSync(path.join(__dirname,'index.js'),'utf8'),
    ['module','require'], {parsingContext:context});
  run(module, name => {
    assert.equal(name,'expo-secure-store');
    if (failed) throw new Error('unregistered');
    return api.namespace;
  });
  return module.exports;
}

test('absence or incomplete support cannot silently persist credentials', async () => {
  for (const provider of [null, {}, {getValueWithKeyAsync(){}}]) {
    const client = await load(provider);
    assert.equal(await client.isAvailable(),false);
    await assert.rejects(client.set('wifi','id1','example'), /unavailable/);
    await assert.rejects(client.get('wifi','id1'), /unavailable/);
    await assert.rejects(client.remove('wifi','id1'), /unavailable/);
  }
});
test('public Expo API scopes records and passes the access policy on every operation', async () => {
  const entries = new Map();
  const check = options => {
    assert.equal(options.keychainService,'org.marathon.r1.credentials');
    assert.equal(options.keychainAccessible,6);
  };
  const client = await load({
    WHEN_UNLOCKED_THIS_DEVICE_ONLY:6,
    async getValueWithKeyAsync(k,o) { check(o); return entries.get(k) ?? null; },
    async setValueWithKeyAsync(v,k,o) { check(o); entries.set(k,v); },
    async deleteValueWithKeyAsync(k,o) { check(o); entries.delete(k); },
  });
  assert.equal(await client.isAvailable(),true);
  await client.set('wifi','id1','sample');
  assert.equal(entries.get('wifi.id1'),'sample');
  assert.equal(await client.get('account','id1'),null);
  assert.equal(await client.get('wifi','id1'),'sample');
  await assert.rejects(client.set('wifi','bad/id','x'),/Invalid/);
  await assert.rejects(client.set('other','id1','x'),/Invalid/);
  await assert.rejects(client.set('account','id1',{}),/Invalid/);
  await client.remove('wifi','id1');
  assert.equal(await client.get('wifi','id1'),null);
});
test('native failures are redacted', async () => {
  const client = await load({WHEN_UNLOCKED_THIS_DEVICE_ONLY:6, getValueWithKeyAsync(){},
    setValueWithKeyAsync(v) { throw new Error('details ' + v); }});
  await assert.rejects(client.set('account','id1','sample'), {message:'Secure storage operation failed'});
});

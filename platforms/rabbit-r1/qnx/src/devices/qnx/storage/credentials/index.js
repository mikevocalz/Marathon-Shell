'use strict';

// This module belongs to trusted React Native clients. Never expose the
// credential API to a web page, the shell's persisted state or its journal.
const service = 'org.marathon.r1.credentials';
function keyFor(kind, id) {
  if ((kind !== 'wifi' && kind !== 'account') ||
      typeof id !== 'string' || !/^[a-zA-Z0-9_-]{1,64}$/.test(id)) {
    throw new Error('Invalid credential identifier');
  }
  return kind + '.' + id;
}

async function provider() {
  try {
    // Expo can throw on import when the native module is missing.
    const store = require('expo-secure-store');
    if (await store.isAvailableAsync() && Number.isInteger(store.WHEN_UNLOCKED_THIS_DEVICE_ONLY)) {
      return store;
    }
  } catch {
    // Do not propagate native error details or switch to unprotected storage.
  }
  throw new Error('Secure storage unavailable');
}

async function isAvailable() {
  try {
    await provider();
    return true;
  } catch {
    return false;
  }
}

async function access(operation, kind, id, value) {
  const key = keyFor(kind, id);
  const store = await provider();
  const options = {
    keychainService: service,
    keychainAccessible: store.WHEN_UNLOCKED_THIS_DEVICE_ONLY,
  };
  try {
    if (operation === 'read') return await store.getItemAsync(key, options);
    if (operation === 'delete') return await store.deleteItemAsync(key, options);
    return await store.setItemAsync(key, value, options);
  } catch {
    throw new Error('Secure storage operation failed');
  }
}

module.exports = {
  isAvailable,
  get: (kind, id) => access('read', kind, id),
  remove: (kind, id) => access('delete', kind, id),
  async set(kind, id, value) {
    if (typeof value !== 'string' || value.length === 0) throw new Error('Invalid credential');
    return access('write', kind, id, value);
  },
};

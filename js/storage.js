'use strict';

// Kept from the first version so people do not lose their saved folder and covers.
const DATABASE = 'music-center';
const STORE = 'kv';

/** Run one request against the key/value store and close the connection afterwards. */
function database(mode, makeRequest) {
  return new Promise((resolve, reject) => {
    const open = indexedDB.open(DATABASE, 1);
    open.onupgradeneeded = () => open.result.createObjectStore(STORE);
    open.onerror = () => reject(open.error);
    open.onsuccess = () => {
      const db = open.result;
      const request = makeRequest(db.transaction(STORE, mode).objectStore(STORE));
      request.onsuccess = () => {
        db.close();
        resolve(request.result);
      };
      request.onerror = () => {
        db.close();
        reject(request.error);
      };
    };
  });
}

const loadValue = (key) => database('readonly', (store) => store.get(key));
const saveValue = (key, value) => database('readwrite', (store) => store.put(value, key));

async function clearSavedData() {
  await database('readwrite', (store) => store.clear()).catch(() => {});
  try {
    localStorage.removeItem('covers');
    localStorage.removeItem('viz');
  } catch {
    /* storage is blocked, so nothing was saved */
  }
}

/** Small settings. Storage can be blocked (private windows), so failures are ignored. */
const preferences = {
  get(key) {
    try {
      return localStorage.getItem(key);
    } catch {
      return null;
    }
  },
  set(key, value) {
    try {
      localStorage.setItem(key, value);
    } catch {
      /* the setting just will not persist */
    }
  },
};

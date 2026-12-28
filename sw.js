'use strict';

/* Keeps the app working offline. Network first, so updates arrive when online. */
const CACHE = 'dotplayer-v3';
const APP_FILES = [
  './',
  'index.html',
  'manifest.webmanifest',
  'icon-192.png',
  'icon-512.png',
  'css/styles.css',
  'js/dom.js',
  'js/storage.js',
  'js/dots.js',
  'js/tags.js',
  'js/library.js',
  'js/covers.js',
  'js/player.js',
  'js/visualizer.js',
  'js/app.js',
];
const APP_URLS = new Set(APP_FILES.map((path) => new URL(path, self.location).href));

self.addEventListener('install', (event) => {
  event.waitUntil(
    caches
      .open(CACHE)
      .then((cache) => cache.addAll(APP_FILES))
      .then(() => self.skipWaiting()),
  );
});

self.addEventListener('activate', (event) => {
  event.waitUntil(
    caches
      .keys()
      .then((names) =>
        Promise.all(
          names
            .filter((name) => /^(music-center|dotplayer)-/.test(name) && name !== CACHE)
            .map((name) => caches.delete(name)),
        ),
      )
      .then(() => self.clients.claim()),
  );
});

self.addEventListener('fetch', (event) => {
  const { request } = event;
  // Only the app's own files are cached; everything else goes straight through.
  if (request.method !== 'GET' || !APP_URLS.has(request.url)) return;
  event.respondWith(
    fetch(request)
      .then((response) => {
        if (response.ok) {
          const copy = response.clone();
          event.waitUntil(caches.open(CACHE).then((cache) => cache.put(request, copy)));
        }
        return response;
      })
      .catch(() => caches.match(request)),
  );
});

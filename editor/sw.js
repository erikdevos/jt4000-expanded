/* Keeps the editor after the first visit, so it opens without a network (the simulator included).
 *
 * Network first: while you are online you always get the current files, so editing the page during
 * development is never hidden behind an old copy. The cache is only the fallback when the network fails.
 * Change CACHE to throw the old copies away. */
"use strict";
const CACHE = "jt4000-editor-v1";
const FILES = [
  "./", "index.html", "data.js", "expanded.wasm", "sim-worklet.js", "manifest.webmanifest",
  "icons/icon.svg", "icons/icon-192.png", "icons/icon-512.png", "icons/apple-touch-icon.png",
];

self.addEventListener("install", e => {
  /* one missing file (data.js or expanded.wasm not built yet) must not stop the rest */
  e.waitUntil(caches.open(CACHE).then(c => Promise.allSettled(FILES.map(f => c.add(f)))).then(() => self.skipWaiting()));
});
self.addEventListener("activate", e => {
  e.waitUntil(caches.keys().then(ks => Promise.all(ks.filter(k => k !== CACHE).map(k => caches.delete(k)))).then(() => self.clients.claim()));
});
self.addEventListener("fetch", e => {
  const req = e.request, url = new URL(req.url);
  if (req.method !== "GET" || url.origin !== location.origin) return;
  e.respondWith(
    fetch(req).then(res => {
      if (res.ok) { const copy = res.clone(); caches.open(CACHE).then(c => c.put(req, copy)); }
      return res;
    }).catch(() => caches.match(req, { ignoreSearch: true }).then(hit => hit || caches.match("index.html"))),
  );
});

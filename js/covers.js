'use strict';

/*
 * Optional online covers from MusicBrainz and the Cover Art Archive.
 * Off until the user asks. Only album and artist names are sent.
 */

const MAX_COVER_BYTES = 10 * 1024 * 1024;
const REQUEST_GAP_MS = 1100; // MusicBrainz allows one request per second
const UUID = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i;

let searchingLoadId = 0;

const onlineCoversEnabled = () => preferences.get('covers') === 'on';
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

/** The artist and album to search for, or null if we cannot tell. */
function lookupNames(album) {
  let artist = album.artist;
  let name = album.name;
  if (artist === 'Unknown artist') {
    const parts = name.split(' - '); // "Artist - Album" folder names
    if (parts.length < 2) return null;
    artist = parts[0];
    name = parts.slice(1).join(' - ');
  }
  if (name === 'Loose tracks') return null;
  // Drop "(2011)", "[Deluxe Edition]" and similar, which confuse the search.
  name = name
    .replace(/\s*[[(](\d{4}|[^\])]*(remaster|deluxe|edition|disc|cd)[^\])]*)[\])]/gi, '')
    .trim();
  return { artist, name };
}

const albumsNeedingCovers = () =>
  library.albums.filter((a) => a.missingCover && lookupNames(a));

function updateCoverButtons() {
  $('covers').hidden = !albumsNeedingCovers().length;
  $('covers').disabled = false;
  $('coversOff').hidden = !onlineCoversEnabled();
}

function setAlbumArt(album, url) {
  album.art = url;
  album.missingCover = false;
  album.tracks.forEach((track) => (track.art = url));
  player.refreshArtwork();
  renderLibrary();
}

async function fetchCover({ artist, name }) {
  const quote = (text) => `"${text.replace(/["\\]/g, ' ')}"`;
  let query = `releasegroup:${quote(name)}`;
  if (artist !== 'Various artists') query += ` AND artist:${quote(artist)}`;

  const search = await fetch(
    `https://musicbrainz.org/ws/2/release-group/?fmt=json&limit=3&query=${encodeURIComponent(query)}`,
  );
  if (!search.ok) throw new Error(`Search failed: ${search.status}`);

  for (const group of (await search.json())['release-groups'] || []) {
    // The id goes into a URL, so accept only the expected shape.
    if (group.score < 90 || !UUID.test(group.id)) continue;
    const response = await fetch(`https://coverartarchive.org/release-group/${group.id}/front-500`);
    if (!response.ok) continue;
    const blob = await response.blob();
    if (SAFE_IMAGE_TYPES.includes(blob.type) && blob.size <= MAX_COVER_BYTES) return blob;
  }
  return null;
}

async function findCovers() {
  const loadId = library.loadId;
  if (searchingLoadId === loadId) return;
  const albums = albumsNeedingCovers();
  if (!albums.length) return;
  searchingLoadId = loadId;
  $('covers').disabled = true;

  let found = 0;
  let failures = 0;
  for (const [index, album] of albums.entries()) {
    if (!onlineCoversEnabled()) break;
    $('status').textContent = `Finding covers ${index + 1} of ${albums.length}`;
    try {
      const blob = await fetchCover(lookupNames(album));
      if (loadId !== library.loadId) return;
      failures = 0;
      if (blob) {
        setAlbumArt(album, createObjectUrl(blob));
        found++;
        saveValue(`art:${album.key}`, blob).catch(() => {});
      }
    } catch {
      if (loadId !== library.loadId) return;
      if (++failures >= 2) break;
    }
    await wait(REQUEST_GAP_MS);
  }

  searchingLoadId = 0;
  updateCoverButtons();
  if (failures) $('status').textContent = 'Cannot reach the cover service. Try again later.';
  else $('status').textContent = `Found ${found} of ${albums.length} missing covers`;
}

/** After a load: restore saved covers, then search online if the user turned that on. */
async function applyCovers(loadId) {
  for (const album of library.albums) {
    if (!album.missingCover) continue;
    const blob = await loadValue(`art:${album.key}`).catch(() => null);
    if (loadId !== library.loadId) return;
    if (blob) setAlbumArt(album, createObjectUrl(blob));
  }
  updateCoverButtons();
  if (onlineCoversEnabled()) findCovers();
}

$('covers').onclick = () => {
  preferences.set('covers', 'on');
  updateCoverButtons();
  findCovers();
};

$('coversOff').onclick = () => {
  preferences.set('covers', 'off');
  updateCoverButtons();
  $('status').textContent = 'Online covers are off';
};

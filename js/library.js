'use strict';

const AUDIO_FILE = /\.(mp3|m4a|aac|flac|ogg|oga|opus|wav|aiff?|webm)$/i;
const IMAGE_FILE = /\.(jpe?g|png|webp|gif)$/i;
const BATCH_SIZE = 8;

const library = {
  tracks: [],
  albums: [],
  tab: 'albums',
  openAlbum: null,
  loadId: 0, // bumped on each load so an older, slower load can stop
  objectUrls: [],
};

const plural = (count, word) => `${count} ${word}${count === 1 ? '' : 's'}`;
const folderOf = (path) => path.slice(0, path.lastIndexOf('/') + 1);

function createObjectUrl(blob) {
  const url = URL.createObjectURL(blob);
  library.objectUrls.push(url);
  return url;
}

/** Image files in each folder, preferring names like cover.jpg or folder.jpg. */
function findFolderCovers(entries) {
  const covers = new Map();
  for (const { file, path } of entries) {
    if (!IMAGE_FILE.test(file.name) || file.size > MAX_IMAGE_BYTES) continue;
    const folder = folderOf(path);
    const preferred = /^(cover|folder|front|album)/i.test(file.name);
    if (preferred || !covers.has(folder)) covers.set(folder, file);
  }
  return covers;
}

async function readTrack({ file, path }) {
  const tags = await readTags(file);
  const folder = folderOf(path);
  const baseName = file.name.replace(/\.[^.]+$/, '');
  return {
    file,
    folder,
    title: tags.title || baseName.replace(/^\d+[\s._-]+/, ''),
    artist: tags.artist || tags.albumArtist || 'Unknown artist',
    albumArtist: tags.albumArtist,
    album: tags.album || folder.split('/').filter(Boolean).pop() || 'Loose tracks',
    number: parseInt(tags.track, 10) || parseInt(baseName, 10) || 0,
    disc: parseInt(tags.disc, 10) || 1,
    picture: tags.picture,
  };
}

function groupIntoAlbums(tracks) {
  const byKey = new Map();
  for (const track of tracks) {
    const key = `${track.album}|${track.albumArtist || track.folder}`.toLowerCase();
    if (!byKey.has(key)) byKey.set(key, { key, name: track.album, tracks: [] });
    byKey.get(key).tracks.push(track);
  }
  const albums = [...byKey.values()].sort((a, b) => a.name.localeCompare(b.name));
  for (const album of albums) {
    album.tracks.sort(
      (a, b) => a.disc - b.disc || a.number - b.number || a.title.localeCompare(b.title),
    );
    const artists = new Set(album.tracks.map((track) => track.artist));
    album.artist =
      album.tracks[0].albumArtist || (artists.size > 1 ? 'Various artists' : [...artists][0]);
  }
  return albums;
}

/** Give every album and track an image URL. Each track keeps its own embedded art. */
function assignArtwork(albums, folderCovers) {
  const urls = new Map();
  const urlFor = (blob) => {
    if (!urls.has(blob)) urls.set(blob, createObjectUrl(blob));
    return urls.get(blob);
  };
  for (const album of albums) {
    const embedded = album.tracks.find((track) => track.picture)?.picture;
    const cover = embedded || folderCovers.get(album.tracks[0].folder);
    album.missingCover = !cover;
    album.art = cover ? urlFor(cover) : makePlaceholderArt(album.key);
    for (const track of album.tracks) {
      track.hasEmbeddedArt = Boolean(track.picture);
      track.art = track.picture ? urlFor(track.picture) : album.art;
      delete track.picture;
    }
  }
}

/** Build the library from a list of { file, path } entries. */
async function loadLibrary(entries) {
  const loadId = ++library.loadId;
  const songs = entries.filter(
    ({ file }) => AUDIO_FILE.test(file.name) && !file.name.startsWith('._'),
  );
  if (!songs.length) {
    $('status').textContent = 'No audio files found there';
    return;
  }

  const tracks = [];
  const pictures = new Map(); // signature -> Blob, so repeated covers use memory once
  for (let start = 0; start < songs.length; start += BATCH_SIZE) {
    const batch = await Promise.all(songs.slice(start, start + BATCH_SIZE).map(readTrack));
    if (loadId !== library.loadId) return;
    for (const track of batch) {
      if (!track.picture) continue;
      const { signature } = track.picture;
      if (!pictures.has(signature)) pictures.set(signature, track.picture);
      track.picture = pictures.get(signature);
    }
    tracks.push(...batch);
    $('status').textContent = `Reading ${tracks.length} of ${songs.length}`;
  }

  library.objectUrls.forEach((url) => URL.revokeObjectURL(url));
  library.objectUrls = [];
  library.albums = groupIntoAlbums(tracks);
  assignArtwork(library.albums, findFolderCovers(entries));
  library.tracks = library.albums.flatMap((album) => album.tracks);
  library.openAlbum = null;

  const withArt = library.tracks.filter((track) => track.hasEmbeddedArt).length;
  $('status').textContent = [
    plural(library.albums.length, 'album'),
    plural(library.tracks.length, 'track'),
    `${withArt} with cover art`,
  ].join(' · ');
  $('tools').hidden = false;
  renderLibrary();
  await applyCovers(loadId);
}

/* ---------- Rendering ---------- */

function trackRow(track, list, index) {
  const playing = player.currentTrack() === track;
  const row = el(
    'button',
    playing ? 'track on' : 'track',
    image(track.art),
    el('span', '', el('b', '', track.title), el('span', '', track.artist)),
  );
  row.onclick = () => player.start(list, index);
  return row;
}

function albumCard(album) {
  const card = el(
    'button',
    'album',
    image(album.art),
    el('b', '', album.name),
    el('span', '', album.artist),
  );
  card.onclick = () => {
    library.openAlbum = album;
    renderLibrary();
    $('tools').scrollIntoView();
  };
  return card;
}

function albumPage(album) {
  const back = el('button', 'pill', 'Back');
  back.onclick = () => {
    library.openAlbum = null;
    renderLibrary();
  };
  const play = el('button', 'pill main', 'Play album');
  play.onclick = () => {
    player.setShuffle(false);
    player.start(album.tracks, 0);
  };
  const shuffle = el('button', 'pill', 'Shuffle');
  shuffle.onclick = () => {
    player.setShuffle(true);
    player.start(album.tracks, Math.floor(Math.random() * album.tracks.length));
  };
  const details = el(
    'div',
    '',
    el('h2', '', album.name),
    el('p', 'label', album.artist),
    el('div', 'row', play, shuffle),
  );
  return [
    back,
    el('div', 'album-header', image(album.art), details),
    ...album.tracks.map((track, i) => trackRow(track, album.tracks, i)),
  ];
}

function renderLibrary() {
  if (!library.tracks.length) return;
  const view = $('view');
  const query = $('search').value.toLowerCase();
  const matches = (text) => text.toLowerCase().includes(query);
  view.textContent = '';

  if (library.openAlbum) {
    view.append(...albumPage(library.openAlbum));
    return;
  }
  if (library.tab === 'albums') {
    const grid = el('div');
    grid.id = 'grid';
    grid.append(...library.albums.filter((a) => matches(`${a.name} ${a.artist}`)).map(albumCard));
    view.append(grid);
  } else {
    const list = library.tracks.filter((t) => matches(`${t.title} ${t.artist} ${t.album}`));
    view.append(...list.map((track, i) => trackRow(track, list, i)));
  }
  if (query && !view.textContent) {
    view.append(el('p', 'empty', 'Nothing matches that search.'));
  }
}

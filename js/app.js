'use strict';

/* Start-up: choosing music, tabs, search and the service worker. */

const MAX_FOLDER_DEPTH = 12;
const canPickDirectory = Boolean(window.showDirectoryPicker) && window.top === window;
let savedFolder = null;

async function scanDirectory(handle, path, found = [], depth = 0) {
  for await (const entry of handle.values()) {
    if (entry.name.startsWith('.')) continue;
    if (entry.kind === 'directory') {
      if (depth < MAX_FOLDER_DEPTH) {
        await scanDirectory(entry, `${path}${entry.name}/`, found, depth + 1);
      }
    } else if (AUDIO_FILE.test(entry.name) || IMAGE_FILE.test(entry.name)) {
      try {
        found.push({ file: await entry.getFile(), path: path + entry.name });
      } catch {
        /* skip files we are not allowed to read */
      }
    }
  }
  return found;
}

async function openFolder(handle) {
  $('status').textContent = 'Scanning folder';
  try {
    await loadLibrary(await scanDirectory(handle, `${handle.name}/`));
  } catch {
    $('status').textContent = 'Could not read that folder';
  }
}

const entriesFromFiles = (files) =>
  [...files].map((file) => ({ file, path: file.webkitRelativePath || file.name }));

$('pickFolder').onclick = async () => {
  if (!canPickDirectory) {
    $('folderInput').click();
    return;
  }
  try {
    const handle = await window.showDirectoryPicker();
    saveValue('dir', handle).catch(() => {});
    await openFolder(handle);
  } catch (error) {
    if (error.name !== 'AbortError') $('folderInput').click();
  }
};

$('pickFiles').onclick = () => $('fileInput').click();

$('folderInput').onchange = $('fileInput').onchange = (event) => {
  if (event.target.files.length) loadLibrary(entriesFromFiles(event.target.files));
  event.target.value = '';
};

$('reopen').onclick = async () => {
  if ((await savedFolder.requestPermission({ mode: 'read' })) !== 'granted') return;
  $('reopen').hidden = true;
  openFolder(savedFolder);
};

// Erases the remembered folder, downloaded covers and settings from this browser.
$('forget').onclick = async () => {
  await clearSavedData();
  location.reload();
};

addEventListener('dragover', (event) => event.preventDefault());
addEventListener('drop', (event) => {
  event.preventDefault();
  if (event.dataTransfer.files.length) loadLibrary(entriesFromFiles(event.dataTransfer.files));
});

$('search').oninput = () => {
  library.openAlbum = null;
  renderLibrary();
};

for (const [id, tab] of [
  ['tabAlbums', 'albums'],
  ['tabSongs', 'songs'],
]) {
  $(id).onclick = () => {
    library.tab = tab;
    library.openAlbum = null;
    $('tabAlbums').setAttribute('aria-pressed', tab === 'albums');
    $('tabSongs').setAttribute('aria-pressed', tab === 'songs');
    renderLibrary();
  };
}

/* ---------- Start-up ---------- */

drawDotText($('logo'), 'DOTPLAYER');

if (canPickDirectory) {
  loadValue('dir')
    .then((handle) => {
      if (!handle) return;
      savedFolder = handle;
      $('reopen').textContent = `Reopen “${handle.name}”`;
      $('reopen').hidden = false;
    })
    .catch(() => {});
}

if ('serviceWorker' in navigator && window.top === window && location.protocol.startsWith('http')) {
  navigator.serviceWorker.register('sw.js').catch(() => {});
}

'use strict';

const player = {
  queue: [],
  index: -1,
  shuffle: false,
  repeat: false,
  sourceUrl: null,

  currentTrack() {
    return this.queue[this.index];
  },

  start(list, index) {
    this.queue = list.slice();
    this.index = index;
    if (this.shuffle) this.shuffleQueue();
    this.playCurrent();
  },

  setShuffle(on) {
    this.shuffle = on;
    $('shuffle').setAttribute('aria-pressed', on);
  },

  /** Fisher-Yates shuffle that keeps the current song first. */
  shuffleQueue() {
    const [current] = this.queue.splice(this.index, 1);
    for (let i = this.queue.length - 1; i > 0; i--) {
      const j = Math.floor(Math.random() * (i + 1));
      [this.queue[i], this.queue[j]] = [this.queue[j], this.queue[i]];
    }
    this.queue.unshift(current);
    this.index = 0;
  },

  playCurrent() {
    const track = this.currentTrack();
    if (!track) return;
    if (this.sourceUrl) URL.revokeObjectURL(this.sourceUrl);
    this.sourceUrl = URL.createObjectURL(track.file);
    audio.src = this.sourceUrl;
    audio.play().catch(() => {});

    $('mini').hidden = false;
    $('miniTitle').textContent = $('title').textContent = track.title;
    $('miniArtist').textContent = track.artist;
    $('artist').textContent = `${track.artist} · ${track.album}`;
    this.showCount();
    this.refreshArtwork();
    renderLibrary();
  },

  showCount() {
    $('count').textContent = `${this.index + 1} / ${this.queue.length}`;
  },

  /** Update every place that shows the current cover, including the lock screen. */
  refreshArtwork() {
    const track = this.currentTrack();
    if (!track) return;
    $('miniArt').src = $('art').src = $('glow').src = track.art;
    if ('mediaSession' in navigator) {
      try {
        navigator.mediaSession.metadata = new MediaMetadata({
          title: track.title,
          artist: track.artist,
          album: track.album,
          artwork: [{ src: track.art, sizes: '512x512' }],
        });
      } catch {
        /* some browsers reject blob artwork */
      }
    }
  },

  /** Move by -1 or +1. `ended` means the song finished on its own. */
  step(direction, ended = false) {
    if (!this.queue.length) return;
    if (direction < 0 && audio.currentTime > 3) {
      audio.currentTime = 0;
      return;
    }
    let next = this.index + direction;
    if (next >= this.queue.length) {
      if (ended && !this.repeat) return;
      next = 0;
    }
    if (next < 0) next = this.queue.length - 1;
    this.index = next;
    this.playCurrent();
  },

  toggle() {
    if (audio.paused) audio.play().catch(() => {});
    else audio.pause();
  },
};

const formatTime = (seconds) => {
  if (!Number.isFinite(seconds)) return '0:00';
  const rest = String(Math.floor(seconds % 60)).padStart(2, '0');
  return `${Math.floor(seconds / 60)}:${rest}`;
};

function showProgress() {
  const fraction = audio.duration ? audio.currentTime / audio.duration : 0;
  $('progressFill').style.width = `${fraction * 100}%`;
  $('seek').value = fraction * 1000;
  drawDotText($('elapsed'), formatTime(audio.currentTime));
  drawDotText($('duration'), formatTime(audio.duration));
}

function showPlayState() {
  const icon = audio.paused ? 'play' : 'pause';
  setIcon('miniPlay', icon);
  setIcon('play', icon);
}

function openNowPlaying() {
  $('now').hidden = false;
  document.body.style.overflow = 'hidden';
  $('closePlayer').focus();
  visualizer.start();
}

function closeNowPlaying() {
  $('now').hidden = true;
  document.body.style.overflow = '';
  $('openPlayer').focus();
}

audio.ontimeupdate = audio.onloadedmetadata = showProgress;
audio.onplay = audio.onpause = showPlayState;
audio.onended = () => player.step(1, true);
audio.onerror = () => {
  if (player.currentTrack()) {
    $('artist').textContent = $('miniArtist').textContent = 'This browser cannot play this file';
  }
};

$('seek').oninput = (event) => {
  if (!audio.duration) return;
  audio.currentTime = (event.target.value / 1000) * audio.duration;
  showProgress();
};
$('miniPlay').onclick = $('play').onclick = () => player.toggle();
$('miniNext').onclick = $('next').onclick = () => player.step(1);
$('previous').onclick = () => player.step(-1);
$('shuffle').onclick = () => {
  player.setShuffle(!player.shuffle);
  if (player.shuffle && player.queue.length) {
    player.shuffleQueue();
    player.showCount();
  }
};
$('repeat').onclick = () => {
  player.repeat = !player.repeat;
  $('repeat').setAttribute('aria-pressed', player.repeat);
};
$('openPlayer').onclick = openNowPlaying;
$('closePlayer').onclick = closeNowPlaying;

addEventListener('keydown', (event) => {
  if (event.key === 'Escape' && !$('now').hidden) closeNowPlaying();
  if (/INPUT|BUTTON/.test(event.target.tagName)) return;
  if (event.code === 'Space' && player.queue.length) {
    event.preventDefault();
    player.toggle();
  }
  if (event.key === 'ArrowRight') audio.currentTime += 5;
  if (event.key === 'ArrowLeft') audio.currentTime -= 5;
});

if ('mediaSession' in navigator) {
  const actions = {
    play: () => player.toggle(),
    pause: () => player.toggle(),
    nexttrack: () => player.step(1),
    previoustrack: () => player.step(-1),
  };
  for (const [name, handler] of Object.entries(actions)) {
    try {
      navigator.mediaSession.setActionHandler(name, handler);
    } catch {
      /* action not supported here */
    }
  }
}

['miniNext', 'next'].forEach((id) => setIcon(id, 'next'));
['previous', 'shuffle', 'repeat'].forEach((id) => setIcon(id, id));
showPlayState();

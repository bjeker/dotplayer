'use strict';

/* Three dot-style visualizations, tinted with a color taken from the cover. */
const visualizer = (() => {
  const MODES = ['Matrix', 'Orbit', 'Wave'];
  const INK = '#f1eee6';
  const DEFAULT_TINT = '#d97757';
  const canvas = $('viz');

  let mode = (Number(preferences.get('viz')) || 0) % MODES.length;
  let enabled = false;
  let frame = 0;
  let spin = 0;
  let audioContext;
  let analyser;
  let source;
  let frequencies;
  let waveform;
  let tint = DEFAULT_TINT;
  let tintSource = '';

  /** Connect the analyser. Called from a tap, as browsers require for audio. */
  function listen() {
    const AudioContext = window.AudioContext || window.webkitAudioContext;
    if (!AudioContext) return;
    if (!audioContext) {
      audioContext = new AudioContext();
      analyser = audioContext.createAnalyser();
      analyser.fftSize = 1024;
      analyser.smoothingTimeConstant = 0.78;
      frequencies = new Uint8Array(analyser.frequencyBinCount);
      waveform = new Uint8Array(analyser.fftSize);
    }
    audioContext.resume();

    if (audio.captureStream) {
      // captureStream only listens, so background playback is not affected.
      try {
        const stream = audio.captureStream();
        if (stream.getAudioTracks().length) {
          source?.disconnect();
          source = audioContext.createMediaStreamSource(stream);
          source.connect(analyser);
        }
      } catch {
        /* the visualizer stays still */
      }
    } else if (!source) {
      // Elsewhere the audio has to pass through the audio context.
      source = audioContext.createMediaElementSource(audio);
      source.connect(analyser);
      analyser.connect(audioContext.destination);
    }
  }

  /** Pick the most vivid color from a tiny copy of the cover. */
  function updateTint() {
    const art = $('art');
    if (tintSource === art.src || !art.complete || !art.naturalWidth) return;
    tintSource = art.src;

    const sample = document.createElement('canvas');
    sample.width = sample.height = 12;
    const context = sample.getContext('2d');
    context.drawImage(art, 0, 0, 12, 12);
    const pixels = context.getImageData(0, 0, 12, 12).data;

    tint = DEFAULT_TINT;
    let best = 0;
    for (let i = 0; i < pixels.length; i += 4) {
      const [r, g, b] = pixels.subarray(i, i + 3);
      const high = Math.max(r, g, b);
      const chroma = high - Math.min(r, g, b);
      if (chroma > 50 && chroma * high > best) {
        best = chroma * high;
        const brighten = 255 / high;
        tint = `rgb(${(r * brighten) | 0}, ${(g * brighten) | 0}, ${(b * brighten) | 0})`;
      }
    }
  }

  /** Loudness (0-1) at a position from low (0) to high (1) frequencies. */
  const level = (position) =>
    analyser ? frequencies[Math.floor(2 + Math.pow(position, 1.7) * 230)] / 255 : 0;

  function dot(context, x, y, radius, color, alpha = 1) {
    context.globalAlpha = alpha;
    context.fillStyle = color;
    context.beginPath();
    context.arc(x, y, radius, 0, Math.PI * 2);
    context.fill();
  }

  function drawMatrix(context, size) {
    const columns = 18;
    const gap = size / (columns + 1);
    for (let column = 0; column < columns; column++) {
      const height = Math.round(level(column / columns) * columns);
      for (let row = 0; row < columns; row++) {
        const lit = row < height;
        const color = lit && row < height - 1 ? tint : INK;
        const radius = gap * (lit ? 0.34 : 0.11);
        dot(context, gap * (column + 1), size - gap * (row + 1), radius, color, lit ? 1 : 0.14);
      }
    }
  }

  function drawOrbit(context, size) {
    const spokes = 64;
    const center = size / 2;
    if (!audio.paused) spin += 0.003;

    let bass = 0;
    for (let i = 0; i < 8; i++) bass += level(i / 64) / 8;

    for (let i = 0; i < spokes; i++) {
      const mirrored = i < spokes / 2 ? i : spokes - 1 - i;
      const length = Math.round(level(mirrored / (spokes / 2)) * 8);
      const angle = (i / spokes) * Math.PI * 2 + spin - Math.PI / 2;
      for (let j = 0; j <= length; j++) {
        const distance = size * (0.27 + j * 0.025);
        const x = center + Math.cos(angle) * distance;
        const y = center + Math.sin(angle) * distance;
        dot(context, x, y, size * 0.0085, j ? tint : INK, 1 - j * 0.07);
      }
    }

    // The cover pulses in the middle like a record.
    const radius = size * (0.17 + bass * 0.05);
    context.globalAlpha = 1;
    context.save();
    context.beginPath();
    context.arc(center, center, radius, 0, Math.PI * 2);
    context.clip();
    if (tintSource) {
      context.drawImage($('art'), center - radius, center - radius, radius * 2, radius * 2);
    }
    context.restore();
    dot(context, center, center, size * 0.018, '#0a0a09');
    dot(context, center, center, size * 0.008, '#d71921');
  }

  function drawWave(context, size) {
    const columns = 48;
    const gap = size / columns;
    const middle = size / 2;
    for (let i = 0; i < columns; i++) {
      const value = analyser ? (waveform[i * 16] - 128) / 128 : 0;
      const x = gap * (i + 0.5);
      const y = middle + value * size * 0.8;
      const steps = Math.round(Math.abs(y - middle) / gap);
      for (let j = 0; j < steps; j++) {
        dot(context, x, middle + Math.sign(value) * j * gap, gap * 0.2, tint, 0.35);
      }
      dot(context, x, y, gap * 0.38, INK);
    }
  }

  const RENDERERS = [drawMatrix, drawOrbit, drawWave];

  function draw() {
    frame = 0;
    if (!enabled || $('now').hidden) return;
    frame = requestAnimationFrame(draw);

    const size = canvas.clientWidth;
    const ratio = Math.min(window.devicePixelRatio || 1, 2);
    if (canvas.width !== size * ratio) canvas.width = canvas.height = size * ratio;
    const context = canvas.getContext('2d');
    context.setTransform(ratio, 0, 0, ratio, 0, 0);
    context.clearRect(0, 0, size, size);

    updateTint();
    if (analyser) {
      analyser.getByteFrequencyData(frequencies);
      analyser.getByteTimeDomainData(waveform);
    }
    RENDERERS[mode](context, size);

    context.globalAlpha = 0.6;
    context.fillStyle = INK;
    context.font = '10px ui-monospace, monospace';
    context.fillText(`${MODES[mode].toUpperCase()} · TAP TO CHANGE`, 16, 22);
    context.globalAlpha = 1;
  }

  /** Start drawing if the visualizer is on and no loop is already running. */
  function start() {
    // Wait a tick so the panel is visible and has a size.
    setTimeout(() => {
      if (!frame) draw();
    });
  }

  $('vizToggle').onclick = () => {
    enabled = !enabled;
    $('vizToggle').setAttribute('aria-pressed', enabled);
    $('art').hidden = enabled;
    canvas.hidden = !enabled;
    if (enabled) {
      listen();
      start();
    }
  };
  canvas.onclick = () => {
    mode = (mode + 1) % MODES.length;
    preferences.set('viz', mode);
  };
  canvas.onkeydown = (event) => {
    if (event.key !== 'Enter' && event.code !== 'Space') return;
    event.preventDefault();
    event.stopPropagation();
    canvas.click();
  };
  audio.addEventListener('playing', () => {
    if (audioContext) listen();
  });
  document.addEventListener('visibilitychange', () => {
    if (!document.hidden) audioContext?.resume();
  });

  return { start };
})();

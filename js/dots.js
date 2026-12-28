'use strict';

// Dot-matrix lettering on a 5x7 grid: one number per row, one bit per dot.
const GLYPHS = {
  0: [14, 17, 19, 21, 25, 17, 14],
  1: [4, 12, 4, 4, 4, 4, 14],
  2: [14, 17, 1, 2, 4, 8, 31],
  3: [30, 1, 1, 14, 1, 1, 30],
  4: [2, 6, 10, 18, 31, 2, 2],
  5: [31, 16, 30, 1, 1, 17, 14],
  6: [6, 8, 16, 30, 17, 17, 14],
  7: [31, 1, 2, 4, 8, 8, 8],
  8: [14, 17, 17, 14, 17, 17, 14],
  9: [14, 17, 17, 15, 1, 2, 12],
  ':': [0, 4, 0, 0, 0, 4, 0],
  A: [14, 17, 17, 31, 17, 17, 17],
  D: [30, 17, 17, 17, 17, 17, 30],
  E: [31, 16, 16, 30, 16, 16, 31],
  L: [16, 16, 16, 16, 16, 16, 31],
  O: [14, 17, 17, 17, 17, 17, 14],
  P: [30, 17, 17, 30, 16, 16, 16],
  R: [30, 17, 17, 30, 20, 18, 17],
  T: [31, 4, 4, 4, 4, 4, 4],
  Y: [17, 17, 10, 4, 4, 4, 4],
};

/** Draw text into an <svg> as dots. Only characters in GLYPHS are drawn. */
function drawDotText(svg, text) {
  let circles = '';
  let x = 0;
  for (const character of text) {
    (GLYPHS[character] || []).forEach((bits, y) => {
      for (let column = 0; column < 5; column++) {
        if (bits & (16 >> column)) {
          circles += `<circle cx="${x + column + 0.5}" cy="${y + 0.5}" r=".4"/>`;
        }
      }
    });
    x += 6;
  }
  svg.setAttribute('viewBox', `0 0 ${x - 1} 7`);
  svg.innerHTML = circles; // built only from numbers above
}

const ICON_PATHS = {
  play: 'M7 4l13 8-13 8z',
  pause: 'M6 4h4v16H6zM14 4h4v16h-4z',
  next: 'M5 5l10 7-10 7zM16 5h3v14h-3z',
  previous: 'M19 5L9 12l10 7zM5 5h3v14H5z',
  shuffle:
    'M16 3l5 4-5 4V8h-2l-7 10H3v-2h3l7-10h3zM3 6h4l2.5 3.5-1.2 1.8L6 8H3zM13.7 12.7L15 16h1v-3l5 4-5 4v-3h-2l-1.5-3.5z',
  repeat: 'M7 6h10V3l4 4-4 4V8H7v4H5V8a2 2 0 012-2zM17 16H7v-3l-4 4 4 4v-3h10a2 2 0 002-2v-4h-2z',
};

function setIcon(id, name) {
  $(id).innerHTML =
    `<svg viewBox="0 0 24 24" aria-hidden="true"><path d="${ICON_PATHS[name]}"/></svg>`;
}

const PLACEHOLDER_COLORS = [
  ['#1f1e1d', '#f1eee6'],
  ['#d97757', '#faf9f5'],
  ['#e8e4da', '#1f1e1d'],
  ['#d71921', '#f1eee6'],
  ['#5f6b57', '#f1eee6'],
];

/** A dot pattern used when an album has no cover. The same name always gives the same art. */
function makePlaceholderArt(seedText) {
  let hash = 2166136261;
  for (const character of seedText) {
    hash = Math.imul(hash ^ character.charCodeAt(0), 16777619) >>> 0;
  }
  const [background, foreground] = PLACEHOLDER_COLORS[hash % PLACEHOLDER_COLORS.length];

  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = 480;
  const context = canvas.getContext('2d');
  context.fillStyle = background;
  context.fillRect(0, 0, 480, 480);
  context.fillStyle = foreground;

  const centerX = 4 + ((hash >>> 3) % 9);
  const centerY = 4 + ((hash >>> 7) % 9);
  const ripple = 0.7 + ((hash >>> 11) % 10) / 10;
  for (let column = 0; column < 16; column++) {
    for (let row = 0; row < 16; row++) {
      const distance = Math.hypot(column - centerX, row - centerY);
      const radius = 2 + 9 * (0.5 + 0.5 * Math.cos(distance * ripple));
      context.beginPath();
      context.arc(15 + column * 30, 15 + row * 30, radius, 0, Math.PI * 2);
      context.fill();
    }
  }
  return canvas.toDataURL('image/png');
}

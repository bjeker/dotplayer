'use strict';

/** Look up an element by id. */
const $ = (id) => document.getElementById(id);

const audio = $('audio');

/**
 * Create an element. Text children are added as text nodes, never parsed as HTML,
 * so song and album names from files cannot inject markup.
 */
function el(tag, className, ...children) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  node.append(...children);
  return node;
}

function image(src) {
  const node = el('img');
  node.src = src;
  node.alt = '';
  node.loading = 'lazy';
  return node;
}

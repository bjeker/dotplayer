'use strict';

/*
 * Reads title, artist, album and cover art from audio files.
 * Files are untrusted input, so every size read from a file is capped and
 * every loop has a limit.
 */

const MAX_TAG_BYTES = 32 * 1024 * 1024;
const MAX_BLOCKS = 5000;
const MAX_IMAGE_BYTES = 15 * 1024 * 1024;
const MAX_TEXT_LENGTH = 300;

// Only plain raster formats. A tag could otherwise claim "text/html" or SVG,
// which would run script if the image were opened on its own.
const SAFE_IMAGE_TYPES = ['image/jpeg', 'image/png', 'image/webp', 'image/gif'];

const VORBIS_FIELDS = {
  TITLE: 'title',
  ARTIST: 'artist',
  ALBUMARTIST: 'albumArtist',
  ALBUM: 'album',
  TRACKNUMBER: 'track',
  DISCNUMBER: 'disc',
};

const ID3_FIELDS = {
  TIT2: 'title',
  TT2: 'title',
  TPE1: 'artist',
  TP1: 'artist',
  TPE2: 'albumArtist',
  TP2: 'albumArtist',
  TALB: 'album',
  TAL: 'album',
  TRCK: 'track',
  TRK: 'track',
  TPOS: 'disc',
  TPA: 'disc',
};

const MP4_FIELDS = {
  '©nam': 'title',
  '©ART': 'artist',
  aART: 'albumArtist',
  '©alb': 'album',
  trkn: 'track',
  disk: 'disc',
  covr: 'picture',
};

/* ---------- Byte helpers ---------- */

async function readBytes(file, start, end) {
  if (end - start > MAX_TAG_BYTES) throw new Error('Tag is too large');
  return new Uint8Array(await file.slice(start, end).arrayBuffer());
}

/** Big-endian 32-bit integer. */
const uint32 = (data, at) =>
  data[at] * 0x1000000 + (data[at + 1] << 16) + (data[at + 2] << 8) + data[at + 3];

/** ID3 "syncsafe" integer: 7 useful bits per byte. */
const syncSafe = (data, at) =>
  (data[at] << 21) | (data[at + 1] << 14) | (data[at + 2] << 7) | data[at + 3];

const decodeText = (data, encoding = 'utf-8') =>
  new TextDecoder(encoding).decode(data).split('\0')[0].trim();

/** Undo ID3 unsynchronisation (a zero byte inserted after every 0xFF). */
const removeUnsync = (data) => data.filter((byte, i) => !(byte === 0 && data[i - 1] === 0xff));

/** Wrap image bytes in a Blob, with a fingerprint so identical covers can be shared. */
function makePicture(data, type) {
  if (data.length > MAX_IMAGE_BYTES) return undefined;
  const safeType = SAFE_IMAGE_TYPES.includes(type) ? type : 'image/jpeg';
  const blob = new Blob([data], { type: safeType });
  let hash = 0;
  const step = Math.max(1, data.length >> 9);
  for (let i = 0; i < data.length; i += step) hash = Math.imul(hash ^ data[i], 16777619);
  blob.signature = `${data.length}:${hash}`;
  return blob;
}

/* ---------- ID3v2 (MP3, and inside WAV/AIFF) ---------- */

/**
 * ID3v2.4 frame sizes should be syncsafe, but some taggers write plain integers.
 * Pick whichever reading lands on the next frame.
 */
function frameSizeV4(data, at) {
  const correct = syncSafe(data, at + 4);
  const plain = uint32(data, at + 4);
  if (correct === plain) return correct;

  const landsOnFrame = (size) => {
    const next = at + 10 + size;
    if (next === data.length) return true;
    if (next > data.length) return false;
    const id = String.fromCharCode(...data.subarray(next, next + 4));
    return !data[next] || /^[A-Z0-9]{4}$/.test(id);
  };
  return landsOnFrame(correct) || !landsOnFrame(plain) ? correct : plain;
}

function readPictureFrame(id, body, tags) {
  const encoding = body[0];
  let position = 1;
  let mime;
  if (id === 'PIC') {
    mime = decodeText(body.subarray(1, 4)) === 'PNG' ? 'image/png' : 'image/jpeg';
    position = 4;
  } else {
    const end = body.indexOf(0, 1);
    mime = decodeText(body.subarray(1, end), 'latin1');
    position = end + 1;
  }
  const kind = body[position++];

  // Skip the description: UTF-16 ends with two zero bytes, others with one.
  if (encoding === 1 || encoding === 2) {
    while (position + 1 < body.length && (body[position] || body[position + 1])) position += 2;
    position += 2;
  } else {
    while (position < body.length && body[position]) position++;
    position++;
  }
  // Kind 3 is the front cover, which wins over any other picture.
  if (!tags.picture || kind === 3) tags.picture = makePicture(body.slice(position), mime);
}

async function readId3(file, tags) {
  const header = await readBytes(file, 0, 10);
  if (decodeText(header.subarray(0, 3)) !== 'ID3') return;

  const version = header[3];
  const unsynced = header[5] & 0x80;
  let data = await readBytes(file, 10, 10 + syncSafe(header, 6));
  if (unsynced && version < 4) data = removeUnsync(data);

  let offset = 0;
  if (header[5] & 0x40 && version > 2) {
    offset = version === 4 ? syncSafe(data, 0) : uint32(data, 0) + 4; // extended header
  }

  const idLength = version === 2 ? 3 : 4;
  const frameHeaderLength = version === 2 ? 6 : 10;
  while (offset + frameHeaderLength <= data.length && data[offset]) {
    const id = decodeText(data.subarray(offset, offset + idLength));
    let size;
    if (version === 2) size = (data[offset + 3] << 16) | (data[offset + 4] << 8) | data[offset + 5];
    else if (version === 4) size = frameSizeV4(data, offset);
    else size = uint32(data, offset + 4);

    const flags = data[offset + 9];
    let body = data.subarray(offset + frameHeaderLength, offset + frameHeaderLength + size);
    if (version === 4 && (flags & 2 || unsynced)) body = removeUnsync(body);
    if (version === 4 && flags & 1) body = body.subarray(4); // data length indicator

    offset += frameHeaderLength + size;
    if (!size) continue;

    const field = ID3_FIELDS[id];
    if (field) {
      const encoding = ['latin1', 'utf-16', 'utf-16be', 'utf-8'][body[0]] || 'utf-8';
      tags[field] = decodeText(body.subarray(1), encoding);
    } else if (id === 'APIC' || id === 'PIC') {
      readPictureFrame(id, body, tags);
    }
  }
}

/* ---------- FLAC, Ogg Vorbis and Opus ---------- */

function readFlacPicture(data, tags) {
  const kind = uint32(data, 0);
  const mimeLength = uint32(data, 4);
  const mime = decodeText(data.subarray(8, 8 + mimeLength));
  let position = 8 + mimeLength;
  position += 4 + uint32(data, position) + 16; // description, then dimensions
  const length = uint32(data, position);
  if (!tags.picture || kind === 3) {
    tags.picture = makePicture(data.slice(position + 4, position + 4 + length), mime);
  }
}

const fromBase64 = (text) => Uint8Array.from(atob(text), (c) => c.charCodeAt(0));

/** Parse a Vorbis comment block. DataView throws if a length points past the end. */
function readVorbisComments(data, tags) {
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  let position = 4 + view.getUint32(0, true); // skip the vendor string
  const count = view.getUint32(position, true);
  position += 4;

  for (let i = 0; i < count; i++) {
    const length = view.getUint32(position, true);
    position += 4;
    const comment = new TextDecoder().decode(data.subarray(position, position + length));
    position += length;

    const equals = comment.indexOf('=');
    const key = comment.slice(0, equals).toUpperCase();
    const value = comment.slice(equals + 1);
    if (Object.hasOwn(VORBIS_FIELDS, key)) tags[VORBIS_FIELDS[key]] = value;
    else if (key === 'METADATA_BLOCK_PICTURE') readFlacPicture(fromBase64(value), tags);
    else if (key === 'COVERART' && !tags.picture) tags.picture = makePicture(fromBase64(value));
  }
}

async function readFlac(file, tags, start) {
  let offset = start + 4;
  let isLast = false;
  for (let block = 0; !isLast && offset < file.size && block < MAX_BLOCKS; block++) {
    const header = await readBytes(file, offset, offset + 4);
    const type = header[0] & 0x7f;
    const length = (header[1] << 16) | (header[2] << 8) | header[3];
    isLast = header[0] & 0x80;
    offset += 4;
    if (type === 4) readVorbisComments(await readBytes(file, offset, offset + length), tags);
    if (type === 6) readFlacPicture(await readBytes(file, offset, offset + length), tags);
    offset += length;
  }
}

/** Ogg splits packets across pages. The second packet holds the comments. */
async function readOgg(file, tags) {
  const parts = [];
  let collected = 0;
  let packet = 0;
  let offset = 0;

  for (let page = 0; offset < file.size && page < MAX_BLOCKS; page++) {
    const header = await readBytes(file, offset, offset + 282);
    if (decodeText(header.subarray(0, 4)) !== 'OggS') return;

    const segmentCount = header[26];
    const segments = header.subarray(27, 27 + segmentCount);
    let position = offset + 27 + segmentCount;
    let run = 0;

    for (let i = 0; i < segmentCount; i++) {
      run += segments[i];
      const packetEnds = segments[i] < 255;
      if (!packetEnds && i < segmentCount - 1) continue;

      if (packet === 1) {
        parts.push(file.slice(position, position + run));
        collected += run;
        if (collected > MAX_TAG_BYTES) return;
      }
      position += run;
      run = 0;

      if (packetEnds) {
        if (packet === 1) {
          const data = new Uint8Array(await new Blob(parts).arrayBuffer());
          // Skip "\x03vorbis" (7 bytes) or "OpusTags" (8 bytes).
          readVorbisComments(data.subarray(data[0] === 3 ? 7 : 8), tags);
          return;
        }
        packet++;
      }
    }
    offset = position;
  }
}

/* ---------- MP4 / M4A ---------- */

function readMp4Boxes(data, tags, depth = 0) {
  if (depth > 8) return;
  for (let position = 0; position + 8 <= data.length;) {
    const size = uint32(data, position);
    if (size < 8) return;
    const id = String.fromCharCode(...data.subarray(position + 4, position + 8));
    const body = data.subarray(position + 8, position + size);
    position += size;

    if (id === 'udta' || id === 'ilst') {
      readMp4Boxes(body, tags, depth + 1);
    } else if (id === 'meta') {
      readMp4Boxes(body.subarray(4), tags, depth + 1);
    } else if (Object.hasOwn(MP4_FIELDS, id) && body.length >= 16) {
      const field = MP4_FIELDS[id];
      const value = body.subarray(16, uint32(body, 0));
      if (field === 'picture') {
        const type = uint32(body, 8) === 14 ? 'image/png' : 'image/jpeg';
        tags.picture = makePicture(value.slice(), type);
      } else if (field === 'track' || field === 'disc') {
        tags[field] = String(value[3]);
      } else {
        tags[field] = decodeText(value);
      }
    }
  }
}

async function readMp4(file, tags) {
  let offset = 0;
  for (let box = 0; offset + 8 <= file.size && box < MAX_BLOCKS; box++) {
    const header = await readBytes(file, offset, offset + 16);
    let size = uint32(header, 0);
    let headerLength = 8;
    if (size === 1) {
      size = uint32(header, 8) * 0x100000000 + uint32(header, 12); // 64-bit size
      headerLength = 16;
    }
    if (!size) size = file.size - offset;
    if (size < 8) return;

    if (decodeText(header.subarray(4, 8)) === 'moov') {
      readMp4Boxes(await readBytes(file, offset + headerLength, offset + size), tags);
      return;
    }
    offset += size;
  }
}

/* ---------- WAV and AIFF ---------- */

/** Both keep an ID3 tag inside a chunk; WAV sizes are little-endian, AIFF big-endian. */
async function readChunked(file, tags, littleEndian) {
  let offset = 12;
  for (let chunk = 0; offset + 8 <= file.size && chunk < MAX_BLOCKS; chunk++) {
    const header = await readBytes(file, offset, offset + 8);
    const size = littleEndian
      ? header[4] + (header[5] << 8) + (header[6] << 16) + header[7] * 0x1000000
      : uint32(header, 4);
    if (decodeText(header.subarray(0, 4)).toLowerCase() === 'id3') {
      await readId3(file.slice(offset + 8, offset + 8 + size), tags);
      return;
    }
    offset += 8 + size + (size & 1);
  }
}

/* ---------- Entry point ---------- */

/** Detect the format from the file's contents, since extensions are often wrong. */
async function readTags(file) {
  const tags = {};
  try {
    const header = await readBytes(file, 0, 12);
    const signature = String.fromCharCode(...header);

    if (signature.startsWith('ID3')) {
      await readId3(file, tags);
      // Some FLAC files have an ID3 tag stuck in front.
      const end = 10 + syncSafe(header, 6) + (header[5] & 0x10 ? 10 : 0);
      if (decodeText(await readBytes(file, end, end + 4)) === 'fLaC')
        await readFlac(file, tags, end);
    } else if (signature.startsWith('fLaC')) {
      await readFlac(file, tags, 0);
    } else if (signature.startsWith('OggS')) {
      await readOgg(file, tags);
    } else if (signature.slice(4, 8) === 'ftyp') {
      await readMp4(file, tags);
    } else if (signature.startsWith('RIFF')) {
      await readChunked(file, tags, true);
    } else if (signature.startsWith('FORM')) {
      await readChunked(file, tags, false);
    }
  } catch {
    // A damaged tag should never stop the song from being listed.
  }
  // Very long names would freeze the page when drawn or searched.
  for (const [field, value] of Object.entries(tags)) {
    if (typeof value === 'string') tags[field] = value.slice(0, MAX_TEXT_LENGTH);
  }
  return tags;
}

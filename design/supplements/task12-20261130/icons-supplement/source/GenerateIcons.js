// Generate 64x64 transparent PNG + SVG icons for IEC61850Simulator.
// No external deps: shapes are rasterised with a small SDF renderer and PNG is
// encoded manually with zlib. Run:  node GenerateIcons.js
'use strict';
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');

let SIZE = 64;
const SS = 4;            // supersampling factor
let W = SIZE * SS;

const NEUTRAL_DARK = [230, 237, 242];
const ACCENT_DARK = [53, 194, 232];
const NEUTRAL_LIGHT = [28, 38, 48];
const ACCENT_LIGHT = [14, 133, 168];

// ---------- shape helpers ----------
const line = (pts, w, c) => ({ t: 'line', pts, w, c });
const poly = (pts, close, stroke, w, fill) => ({ t: 'poly', pts, close: !!close, stroke, w, fill });
const circle = (c, r, stroke, w, fill) => ({ t: 'circle', c, r, stroke, w, fill });
const rrect = (x, y, w, h, r, stroke, sw, fill) => ({ t: 'rrect', x, y, rw: w, rh: h, r, stroke, sw, fill });

function arcPts(cx, cy, r, a0, a1, steps = 40) {
  const out = [];
  for (let i = 0; i <= steps; i++) {
    const a = a0 + (a1 - a0) * (i / steps);
    out.push([cx + Math.cos(a) * r, cy + Math.sin(a) * r]);
  }
  return out;
}
const DEG = Math.PI / 180;

// ---------- geometry tests ----------
function segDist(px, py, x1, y1, x2, y2) {
  const dx = x2 - x1, dy = y2 - y1;
  const l2 = dx * dx + dy * dy;
  let t = l2 === 0 ? 0 : ((px - x1) * dx + (py - y1) * dy) / l2;
  t = Math.max(0, Math.min(1, t));
  return Math.hypot(px - (x1 + t * dx), py - (y1 + t * dy));
}
function polyDist(px, py, pts, close) {
  let d = Infinity;
  for (let i = 0; i < pts.length - 1; i++) {
    d = Math.min(d, segDist(px, py, pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1]));
  }
  if (close && pts.length > 2) {
    const a = pts[pts.length - 1], b = pts[0];
    d = Math.min(d, segDist(px, py, a[0], a[1], b[0], b[1]));
  }
  return d;
}
function inPoly(px, py, pts) {
  let inside = false;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const xi = pts[i][0], yi = pts[i][1], xj = pts[j][0], yj = pts[j][1];
    if ((yi > py) !== (yj > py) && px < ((xj - xi) * (py - yi)) / (yj - yi) + xi) inside = !inside;
  }
  return inside;
}
function rrectDist(px, py, x, y, w, h, r) {
  const cx = x + w / 2, cy = y + h / 2;
  const qx = Math.abs(px - cx) - (w / 2 - r);
  const qy = Math.abs(py - cy) - (h / 2 - r);
  const ax = Math.max(qx, 0), ay = Math.max(qy, 0);
  return Math.hypot(ax, ay) + Math.min(Math.max(qx, qy), 0) - r;
}

// ---------- rasteriser ----------
function cov(shape, px, py) {
  // returns {a: coverage 0..1 of stroke/fill geometry, c:[r,g,b]}
  if (shape.t === 'line' || (shape.t === 'poly' && !shape.fill)) {
    const d = polyDist(px, py, shape.pts, shape.close);
    return d <= shape.w / 2 ? { a: 1, c: shape.c || shape.stroke } : null;
  }
  if (shape.t === 'poly' && shape.fill) {
    return inPoly(px, py, shape.pts) ? { a: 1, c: shape.fill } : null;
  }
  if (shape.t === 'circle') {
    const d = Math.hypot(px - shape.c[0], py - shape.c[1]);
    if (shape.fill) {
      const r = shape.r - (shape.w || 0) / 2;
      if (d <= r) return { a: 1, c: shape.fill };
      return null;
    }
    return Math.abs(d - shape.r) <= (shape.w || 3) / 2 ? { a: 1, c: shape.stroke } : null;
  }
  if (shape.t === 'rrect') {
    const d = rrectDist(px, py, shape.x, shape.y, shape.rw, shape.rh, shape.r);
    if (shape.fill && d <= -(shape.sw || 0) / 2) return { a: 1, c: shape.fill };
    if (!shape.fill) return Math.abs(d) <= (shape.sw || 3) / 2 ? { a: 1, c: shape.stroke } : null;
    return null;
  }
  return null;
}

function render(shapes) {
  const acc = new Float64Array(SIZE * SIZE * 4); // premultiplied-ish accumulation
  for (let sy = 0; sy < W; sy++) {
    const py = (sy + 0.5) / SS;
    for (let sx = 0; sx < W; sx++) {
      const px = (sx + 0.5) / SS;
      let r = 0, g = 0, b = 0, a = 0;
      for (const s of shapes) {
        const hit = cov(s, px, py);
        if (!hit) continue;
        // over-composite on top of what we already have (shapes listed back-to-front)
        const sa = hit.a;
        r = hit.c[0] * sa + r * (1 - sa);
        g = hit.c[1] * sa + g * (1 - sa);
        b = hit.c[2] * sa + b * (1 - sa);
        a = sa + a * (1 - sa);
      }
      const i = (Math.floor(sy / SS) * SIZE + Math.floor(sx / SS)) * 4;
      acc[i] += r; acc[i + 1] += g; acc[i + 2] += b; acc[i + 3] += a;
    }
  }
  const n = SS * SS;
  const out = Buffer.alloc(SIZE * SIZE * 4);
  for (let p = 0; p < SIZE * SIZE; p++) {
    const a = acc[p * 4 + 3] / n;
    out[p * 4 + 3] = Math.round(Math.max(0, Math.min(1, a)) * 255);
    if (a > 0.0001) {
      out[p * 4 + 0] = Math.round(Math.max(0, Math.min(255, acc[p * 4 + 0] / n / a)));
      out[p * 4 + 1] = Math.round(Math.max(0, Math.min(255, acc[p * 4 + 1] / n / a)));
      out[p * 4 + 2] = Math.round(Math.max(0, Math.min(255, acc[p * 4 + 2] / n / a)));
    }
  }
  return out;
}

// ---------- PNG encoder ----------
const CRC_TABLE = (() => {
  const t = new Int32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    t[n] = c;
  }
  return t;
})();
function crc32(buf) {
  let c = -1;
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  return (c ^ -1) >>> 0;
}
function chunk(type, data) {
  const len = Buffer.alloc(4);
  len.writeUInt32BE(data.length);
  const t = Buffer.from(type, 'ascii');
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(Buffer.concat([t, data])));
  return Buffer.concat([len, t, data, crc]);
}
function encodePNG(rgba, w, h) {
  const raw = Buffer.alloc((w * 4 + 1) * h);
  for (let y = 0; y < h; y++) {
    raw[y * (w * 4 + 1)] = 0;
    rgba.copy(raw, y * (w * 4 + 1) + 1, y * w * 4, (y + 1) * w * 4);
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8;  // bit depth
  ihdr[9] = 6;  // RGBA
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw, { level: 9 })),
    chunk('IEND', Buffer.alloc(0)),
  ]);
}

// ---------- SVG writer ----------
const hex = (c) => '#' + c.map((v) => v.toString(16).padStart(2, '0')).join('');
function toSVG(shapes) {
  const body = shapes.map((s) => {
    if (s.t === 'line') {
      return `<polyline points="${s.pts.map((p) => p.join(',')).join(' ')}" fill="none" stroke="${hex(s.c)}" stroke-width="${s.w}"/>`;
    }
    if (s.t === 'poly') {
      return `<polygon points="${s.pts.map((p) => p.join(',')).join(' ')}" fill="${s.fill ? hex(s.fill) : 'none'}" stroke="${s.fill ? 'none' : hex(s.stroke)}" stroke-width="${s.fill ? 0 : s.w}"/>`;
    }
    if (s.t === 'circle') {
      return s.fill
        ? `<circle cx="${s.c[0]}" cy="${s.c[1]}" r="${s.r}" fill="${hex(s.fill)}"/>`
        : `<circle cx="${s.c[0]}" cy="${s.c[1]}" r="${s.r}" fill="none" stroke="${hex(s.stroke)}" stroke-width="${s.w}"/>`;
    }
    if (s.t === 'rrect') {
      return `<rect x="${s.x}" y="${s.y}" width="${s.rw}" height="${s.rh}" rx="${s.r}" fill="${s.fill ? hex(s.fill) : 'none'}" stroke="${s.fill ? 'none' : hex(s.stroke)}" stroke-width="${s.fill ? 0 : s.sw}"/>`;
    }
    return '';
  }).join('\n  ');
  return `<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64" fill="none" stroke-linecap="round" stroke-linejoin="round">\n  ${body}\n</svg>\n`;
}

// ---------- icon definitions ----------
// sw = standard stroke width, 3.5 at 64px
function build(N, A, sw = 3.4) {
  const t = sw * 0.62;
  return {
    app: [
      rrect(7, 7, 50, 50, 12, A, sw),
      poly([[15, 40], [23, 40], [23, 27], [31, 27], [31, 47], [39, 47], [39, 21], [47, 21]], false, N, sw),
      circle([47, 21], 3.4, null, 0, A),
    ],
    'scl-analysis': [
      poly([[12, 8], [37, 8], [48, 19], [48, 54], [12, 54]], true, N, sw),
      line([[37, 8], [37, 19], [48, 19]], t, N),
      line([[19, 27], [36, 27]], t, N),
      line([[19, 34], [31, 34]], t, N),
      circle([41, 41], 8.4, A, sw),
      line([[47, 47], [54, 54]], sw, A),
    ],
    'model-read': [
      rrect(11, 7, 42, 17, 4, N, sw),
      line([[18, 15.5], [30, 15.5]], t, N),
      circle([44, 15.5], 2.6, null, 0, A),
      line([[32, 24], [32, 36]], sw, A),
      poly([[26, 30], [32, 37], [38, 30]], false, A, sw),
      line([[16, 44], [48, 44]], t, N),
      line([[22, 51], [42, 51]], t, N),
      line([[28, 57], [36, 57]], t, N),
    ],
    'sim': [
      rrect(8, 10, 30, 44, 5, N, sw),
      line([[8, 25], [38, 25]], t, N),
      line([[8, 39], [38, 39]], t, N),
      circle([15, 17.5], 2.4, null, 0, A),
      circle([15, 32], 2.4, null, 0, A),
      circle([15, 46], 2.4, null, 0, A),
      line(arcPts(42, 32, 6, -55 * DEG, 55 * DEG), sw, A),
      line(arcPts(42, 32, 11.5, -55 * DEG, 55 * DEG), sw * 0.85, A),
      line(arcPts(42, 32, 17, -55 * DEG, 55 * DEG), sw * 0.7, A),
    ],
    'monitor': [
      rrect(5, 10, 54, 33, 4, N, sw),
      line([[24, 51], [40, 51]], t, N),
      line([[32, 43], [32, 51]], t, N),
      poly([[11, 27], [19, 27], [23, 18], [29, 36], [35, 23], [41, 30], [53, 30]], false, A, sw),
    ],
    'observe': [
      rrect(5, 7, 54, 50, 5, N, sw * 0.85),
      rrect(11, 13, 17, 15, 2.5, N, t),
      rrect(36, 13, 17, 15, 2.5, N, t),
      rrect(11, 35, 17, 15, 2.5, N, t),
      rrect(36, 35, 17, 15, 2.5, A, 0, A),
      circle([44.5, 42.5], 3.2, null, 0, N),
    ],
    'diagnostics': [
      poly([[5, 38], [15, 38], [21, 22], [28, 48], [34, 31], [39, 38], [59, 38]], false, A, sw),
      line([[10, 50], [54, 50]], t, N),
      line([[10, 24], [22, 24]], t, N),
      line([[42, 24], [54, 24]], t, N),
      circle([32, 13], 2.8, null, 0, N),
    ],
    'settings': [
      line([[8, 19], [56, 19]], t, N),
      line([[8, 32], [56, 32]], t, N),
      line([[8, 45], [56, 45]], t, N),
      circle([24, 19], 5.6, null, 0, A),
      circle([42, 32], 5.6, null, 0, N),
      circle([29, 45], 5.6, null, 0, A),
    ],
    'help': [
      circle([32, 32], 24, N, sw),
      line([[32, 30], [32, 44]], sw, A),
      circle([32, 20.5], 3.2, null, 0, A),
    ],
  };
}

function setSize(sz) { SIZE = sz; W = sz * SS; }

// ---------- ICO (multi-size, PNG-compressed entries) ----------
function encodeICO(entries) {
  const n = entries.length;
  const header = Buffer.alloc(6);
  header.writeUInt16LE(0, 0); header.writeUInt16LE(1, 2); header.writeUInt16LE(n, 4);
  const dir = Buffer.alloc(16 * n);
  let offset = 6 + 16 * n;
  entries.forEach((e, i) => {
    const o = i * 16;
    dir[o] = e.size >= 256 ? 0 : e.size;
    dir[o + 1] = e.size >= 256 ? 0 : e.size;
    dir[o + 2] = 0; dir[o + 3] = 0;
    dir.writeUInt16LE(1, o + 4);
    dir.writeUInt16LE(32, o + 6);
    dir.writeUInt32LE(e.png.length, o + 8);
    dir.writeUInt32LE(offset, o + 12);
    offset += e.png.length;
  });
  return Buffer.concat([header, dir, ...entries.map((e) => e.png)]);
}

const OUT = __dirname;
const dirs = {
  dark: OUT,
  light: path.join(OUT, 'light'),
  svg: path.join(OUT, 'svg'),
};
for (const d of Object.values(dirs)) fs.mkdirSync(d, { recursive: true });

const darkSet = build(NEUTRAL_DARK, ACCENT_DARK);
const lightSet = build(NEUTRAL_LIGHT, ACCENT_LIGHT);

const names = {
  app: 'app',
  'scl-analysis': 'module-scl-analysis',
  'model-read': 'module-model-read',
  sim: 'module-ied-sim',
  monitor: 'module-monitor',
  observe: 'module-observe',
  diagnostics: 'module-diagnostics',
  settings: 'module-settings',
  help: 'module-help',
};

for (const key of Object.keys(names)) {
  const base = names[key];
  fs.writeFileSync(path.join(dirs.dark, base + '.png'), encodePNG(render(darkSet[key]), SIZE, SIZE));
  fs.writeFileSync(path.join(dirs.light, base + '.png'), encodePNG(render(lightSet[key]), SIZE, SIZE));
  fs.writeFileSync(path.join(dirs.svg, base + '.svg'), toSVG(darkSet[key]));
  console.log('wrote', base);
}
const icoSizes = [16, 24, 32, 48, 64, 128, 256];
const icoEntries = icoSizes.map((sz) => {
  setSize(sz);
  return { size: sz, png: encodePNG(render(darkSet.app), sz, sz) };
});
fs.writeFileSync(path.join(OUT, 'app.ico'), encodeICO(icoEntries));
setSize(64);
console.log('wrote app.ico (' + icoSizes.join('/') + ')');
console.log('done:', Object.keys(names).length, 'icons x (dark png + light png + svg)');

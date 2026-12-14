// TreeLogic Lab: browser side. Talks to the C++ backend through /api/*.
"use strict";

const $ = (sel) => document.querySelector(sel);
const fmt = (n, digits = 1) => Number(n).toLocaleString(undefined, { maximumFractionDigits: digits });
const escapeHtml = (s) => String(s).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);

// ---------- API ----------

async function api(path, { method = "GET", body, binary = false } = {}) {
  const res = await fetch(path, { method, body });
  if (!res.ok) {
    let message = res.statusText;
    try { message = (await res.json()).error; } catch (_) {}
    throw new Error(message);
  }
  return binary ? new Uint8Array(await res.arrayBuffer()) : res.json();
}

function setStatus(ok, text) {
  const el = $("#status");
  el.className = "status " + (ok ? "ok" : "bad");
  el.textContent = text;
}

async function busy(button, work) {
  if (button) button.disabled = true;
  try { await work(); setStatus(true, "backend connected"); }
  catch (err) { setStatus(false, err.message); console.error(err); }
  finally { if (button) button.disabled = false; }
}

// ---------- tabs ----------

document.querySelectorAll(".tab").forEach((tab) => tab.addEventListener("click", () => {
  document.querySelectorAll(".tab").forEach((t) => t.classList.toggle("active", t === tab));
  document.querySelectorAll(".panel").forEach((p) => p.classList.toggle("active", p.id === "tab-" + tab.dataset.tab));
}));

// ================= DATA TREES =================

const encoder = new TextEncoder();

function renderBitPath(path, label) {
  const bits = escapeHtml(path).replace(/[01]/g, (b) => `<span class="b${b}">${b}</span>`);
  $("#bit-path").innerHTML = path ? `<span class="muted small">${label} — one tree node per bit:</span><br>${bits}` : "";
}

function renderOpResult(result, kind) {
  const rows = result.engines.map((e) => {
    const value = kind === "insert" ? `${fmt(e.insert_us, 2)} µs`
      : `<span class="${e.found ? "yes" : "no"}">${e.found ? "found" : "not found"}</span> · ${fmt(e.lookup_us, 2)} µs`;
    return `<tr><td>${escapeHtml(e.name)}</td><td class="num">${value}</td></tr>`;
  }).join("");
  const note = kind === "insert" && result.already_stored ? `<p class="muted small">Already stored — trees unchanged.</p>` : "";
  $("#op-result").innerHTML = `${note}<table><thead><tr><th>tree</th><th class="num">${kind === "insert" ? "insert time" : "search"}</th></tr></thead><tbody>${rows}</tbody></table>`;
}

async function insertBytes(bytes) { return api("/api/data/insert", { method: "POST", body: bytes }); }

async function refreshItems() {
  const data = await api("/api/data/items");
  $("#data-summary").textContent = `${fmt(data.items.length)} items · ${fmt(data.total_bytes, 0)} bytes · BinaryTree has ${fmt(data.binary_tree_nodes, 0)} nodes`;
  $("#items tbody").innerHTML = data.items.map((it) =>
    `<tr><td class="mono">${escapeHtml(it.preview) || '<span class="muted">(empty)</span>'}</td><td class="num">${it.size}</td><td class="mono muted">${escapeHtml(it.bit_path)}</td></tr>`).join("")
    + (data.truncated ? `<tr><td colspan="3" class="muted">… first 500 shown</td></tr>` : "");
}

$("#btn-insert").addEventListener("click", (e) => busy(e.target, async () => {
  const result = await insertBytes(encoder.encode($("#item-text").value));
  renderBitPath(result.bit_path, "Path inserted");
  renderOpResult(result, "insert");
  await refreshItems();
}));

$("#btn-contains").addEventListener("click", (e) => busy(e.target, async () => {
  const result = await api("/api/data/contains", { method: "POST", body: encoder.encode($("#item-text").value) });
  renderBitPath(result.bit_path, "Path searched");
  renderOpResult(result, "contains");
}));

$("#item-file").addEventListener("change", (e) => busy(null, async () => {
  let last;
  for (const file of e.target.files) last = await insertBytes(new Uint8Array(await file.arrayBuffer()));
  if (last) { renderBitPath(last.bit_path, "Last file's path"); renderOpResult(last, "insert"); }
  e.target.value = "";
  await refreshItems();
}));

$("#btn-reset").addEventListener("click", (e) => busy(e.target, async () => {
  await api("/api/data/reset", { method: "POST" });
  $("#op-result").innerHTML = ""; renderBitPath("");
  await refreshItems();
}));

const EXAMPLES = {
  words: () => "tree node leaf root branch binary radix trie avl balance bit byte pixel color octree quadtree search insert path prefix".split(" ").map((w) => encoder.encode(w)),
  paths: () => ["/home/alex/docs/cv.pdf", "/home/alex/docs/notes.txt", "/home/alex/images/cat.png", "/home/alex/images/dog.png",
    "/home/alex/src/main.cpp", "/home/alex/src/tree.hpp", "/home/alex/music/song.mp3", "/var/log/syslog"].map((p) => encoder.encode(p)),
  prefixes: () => ["", "a", "ab", "abc", "abcd", "abd", "b"].map((p) => encoder.encode(p)),
  binary: () => [new Uint8Array([0, 255]), new Uint8Array([0]), new Uint8Array([255, 0, 255, 0]), new Uint8Array([137, 80, 78, 71, 13, 10, 26, 10]), crypto.getRandomValues(new Uint8Array(32))],
};

document.querySelectorAll("[data-example]").forEach((btn) => btn.addEventListener("click", () => busy(btn, async () => {
  let last;
  for (const item of EXAMPLES[btn.dataset.example]()) last = await insertBytes(item);
  renderBitPath(last.bit_path, "Last item's path");
  renderOpResult(last, "insert");
  await refreshItems();
})));

function barsCell(value, max, alt = false) {
  return `<div class="bar ${alt ? "alt" : ""}" style="width:${Math.max(2, (value / max) * 100)}%"></div>`;
}

$("#btn-bench").addEventListener("click", (e) => busy(e.target, async () => {
  $("#bench").innerHTML = `<p class="muted">Running…</p>`;
  const r = await api(`/api/data/benchmark?count=${$("#bench-count").value}&length=${$("#bench-length").value}`, { method: "POST" });
  const maxInsert = Math.max(...r.results.map((x) => x.insert_ms));
  const maxLookup = Math.max(...r.results.map((x) => x.lookup_ms));
  const trees = r.results.filter((x) => x.name !== "hash set");
  const fastest = (key) => trees.reduce((a, b) => (b[key] < a[key] ? b : a)).name;
  const bestInsert = fastest("insert_ms"), bestLookup = fastest("lookup_ms");
  $("#bench").innerHTML = `<table><thead><tr><th>tree</th><th>shape</th><th class="num">insert ms</th><th style="width:18%"></th><th class="num">lookup ms</th><th style="width:18%"></th><th class="num">absent ms</th><th>ok</th></tr></thead><tbody>${
    r.results.map((x) => `<tr><td>${escapeHtml(x.name)}</td><td class="muted">${escapeHtml(x.shape)}</td>
      <td class="num">${fmt(x.insert_ms)}${x.name === bestInsert ? '<span class="best">fastest tree</span>' : ""}</td><td>${barsCell(x.insert_ms, maxInsert)}</td>
      <td class="num">${fmt(x.lookup_ms)}${x.name === bestLookup ? '<span class="best">fastest tree</span>' : ""}</td><td>${barsCell(x.lookup_ms, maxLookup, true)}</td>
      <td class="num">${fmt(x.miss_lookup_ms)}</td><td class="${x.all_found ? "yes" : "no"}">${x.all_found ? "✓" : "✗"}</td></tr>`).join("")
  }</tbody></table><p class="muted small">${fmt(r.count, 0)} random keys of ${r.length} bytes. The BinaryTree needed ${fmt(r.binary_tree_nodes, 0)} nodes (8 per stored byte, minus shared prefixes).</p>`;
}));

// ================= IMAGE TREES =================

const canvas = $("#canvas"), overlay = $("#overlay");
const ctx = canvas.getContext("2d"), octx = overlay.getContext("2d");
let image = null;  // { width, height, rgb: Uint8Array, original: ImageData }
let selectedColor = null;

function makeExample(kind, size) {
  const rgb = new Uint8Array(size * size * 3);
  let seed = 7;  // xorshift32: good enough to give (almost) every pixel its own colour
  const rand = () => { seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0; return seed & 255; };
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    let c;
    if (kind === "checker") c = ((x >> 5) + (y >> 5)) & 1 ? [30, 110, 200] : [245, 245, 240];
    else if (kind === "gradient") c = [(x * 255) / size, (y * 255) / size, ((x ^ y) & 0xf0)];
    else if (kind === "noise") c = [rand(), rand(), rand()];
    else {  // shapes: sky, sun, ground, house
      const u = x / size, v = y / size;
      c = v > 0.7 ? [70, 150, 80] : [150, 200, 240];
      if ((u - 0.75) ** 2 + (v - 0.2) ** 2 < 0.01) c = [255, 210, 60];
      if (u > 0.2 && u < 0.5 && v > 0.45 && v <= 0.7) c = [200, 90, 70];
      if (v > 0.3 && v <= 0.45 && Math.abs(u - 0.35) < (v - 0.3) * 1.0) c = [120, 60, 50];
      if (u > 0.32 && u < 0.38 && v > 0.58 && v <= 0.7) c = [80, 50, 30];
    }
    rgb.set(c.map(Math.floor), (y * size + x) * 3);
  }
  return { width: size, height: size, rgb };
}

function fileToImage(file, maxSide) {
  return new Promise((resolve, reject) => {
    const img = new Image();
    img.onload = () => {
      const scale = Math.min(1, maxSide / Math.max(img.width, img.height));
      const width = Math.max(1, Math.round(img.width * scale)), height = Math.max(1, Math.round(img.height * scale));
      const c = document.createElement("canvas"); c.width = width; c.height = height;
      const g = c.getContext("2d"); g.drawImage(img, 0, 0, width, height);
      const rgba = g.getImageData(0, 0, width, height).data, rgb = new Uint8Array(width * height * 3);
      for (let i = 0, j = 0; i < rgba.length; i += 4, j += 3) { rgb[j] = rgba[i]; rgb[j + 1] = rgba[i + 1]; rgb[j + 2] = rgba[i + 2]; }
      URL.revokeObjectURL(img.src);
      resolve({ width, height, rgb });
    };
    img.onerror = () => reject(new Error("could not decode that image"));
    img.src = URL.createObjectURL(file);
  });
}

function drawRGB(rgb, width, height) {
  for (const c of [canvas, overlay]) { c.width = width; c.height = height; }
  const data = ctx.createImageData(width, height);
  for (let i = 0, j = 0; j < rgb.length; i += 4, j += 3) { data.data[i] = rgb[j]; data.data[i + 1] = rgb[j + 1]; data.data[i + 2] = rgb[j + 2]; data.data[i + 3] = 255; }
  ctx.putImageData(data, 0, 0);
}

function stat(value, label) { return `<div class="stat"><b>${value}</b><span>${label}</span></div>`; }

async function loadImage(next) {
  image = next; selectedColor = null;
  drawRGB(image.rgb, image.width, image.height);
  $("#view").value = "original";
  $("#pixel-info").innerHTML = "";
  $("#image-stats").innerHTML = `<p class="muted">Building trees…</p>`;
  const r = await api(`/api/image?width=${image.width}&height=${image.height}&tile=${$("#tile").value}`, { method: "POST", body: image.rgb });
  const kb = (b) => fmt(b / 1024) + " KB";
  $("#image-stats").innerHTML = `
    <div class="stats">${stat(`${r.width}×${r.height}`, "pixels")}${stat(fmt(r.distinct_colors, 0), "distinct colours")}${stat(kb(r.raw_bytes), "raw RGB size")}</div>
    <table><thead><tr><th></th><th class="num">PixelTree</th><th class="num">PAQO</th></tr></thead><tbody>
      <tr><td>build time</td><td class="num">${fmt(r.pixeltree.build_ms, 2)} ms</td><td class="num">${fmt(r.paqo.build_ms, 2)} ms</td></tr>
      <tr><td>structure</td><td class="num">${fmt(r.pixeltree.color_nodes, 0)} octree nodes<br>${fmt(r.pixeltree.spatial_nodes, 0)} quadtree nodes</td>
          <td class="num">${fmt(r.paqo.unique_tiles, 0)} unique of ${fmt(r.paqo.total_tiles, 0)} tiles (${r.paqo.tile}px)<br>${kb(r.paqo.payload_bytes)} encoded</td></tr>
      <tr><td>exact rebuild</td><td class="num ${r.pixeltree.lossless ? "yes" : "no"}">${r.pixeltree.lossless ? "lossless ✓" : "mismatch ✗"}</td>
          <td class="num ${r.paqo.lossless ? "yes" : "no"}">${r.paqo.lossless ? "lossless ✓" : "mismatch ✗"}</td></tr>
    </tbody></table>`;
  await drawOverlay();
}

async function drawOverlay() {
  octx.clearRect(0, 0, overlay.width, overlay.height);
  if (!image) return;
  if ($("#show-match").checked && selectedColor) {
    const [r, g, b] = selectedColor;
    const mask = await api(`/api/image/find-mask?r=${r}&g=${g}&b=${b}`, { binary: true });
    const shade = octx.createImageData(image.width, image.height);
    for (let i = 0; i < image.width * image.height; i++) {
      const hit = (mask[i >> 3] >> (i & 7)) & 1;
      shade.data[i * 4 + 3] = hit ? 0 : 150;  // dim everything that is NOT the colour
    }
    octx.putImageData(shade, 0, 0);
  }
  if ($("#show-regions").checked) {
    const regions = await api("/api/image/regions?limit=60000");
    octx.strokeStyle = "rgba(255, 60, 200, 0.85)";
    octx.lineWidth = Math.max(0.5, image.width / 512);
    const rc = regions.rects;
    for (let i = 0; i < rc.length; i += 4) octx.strokeRect(rc[i] + 0.25, rc[i + 1] + 0.25, rc[i + 2] - 0.5, rc[i + 3] - 0.5);
    if (regions.total > regions.returned) {
      octx.fillStyle = "rgba(0,0,0,.7)"; octx.fillRect(0, 0, overlay.width, 18 * image.width / 256);
      octx.fillStyle = "#fff"; octx.font = `${12 * image.width / 256}px system-ui`;
      octx.fillText(`showing ${regions.returned} of ${regions.total} regions`, 4, 13 * image.width / 256);
    }
  }
}

function swatch(c) { return `<span class="swatch" style="background:rgb(${c.join(",")})"></span>rgb(${c.join(", ")})`; }

canvas.addEventListener("click", (e) => busy(null, async () => {
  if (!image) return;
  const rect = canvas.getBoundingClientRect();
  const x = Math.min(image.width - 1, Math.floor(((e.clientX - rect.left) / rect.width) * image.width));
  const y = Math.min(image.height - 1, Math.floor(((e.clientY - rect.top) / rect.height) * image.height));
  const p = await api(`/api/image/pixel?x=${x}&y=${y}`);
  selectedColor = p.pixeltree.color;
  const f = await api(`/api/image/find?r=${selectedColor[0]}&g=${selectedColor[1]}&b=${selectedColor[2]}`);
  const share = (100 * f.count) / (image.width * image.height);
  $("#pixel-info").innerHTML = `<h2 style="margin-top:16px">Pixel (${x}, ${y})</h2>
    <table><thead><tr><th>question</th><th class="num">PixelTree</th><th class="num">PAQO</th></tr></thead><tbody>
      <tr><td>colour at (x, y)</td><td class="num">${swatch(p.pixeltree.color)}<br><span class="muted">${fmt(p.pixeltree.us, 2)} µs · quadtree descent</span></td>
          <td class="num">${swatch(p.paqo.color)}<br><span class="muted">${fmt(p.paqo.us, 2)} µs · tile decode</span></td></tr>
      <tr><td>all pixels with this colour</td><td class="num">${fmt(f.count, 0)} pixels (${fmt(share)}%)<br><span class="muted">${fmt(f.pixeltree_us, 1)} µs · octree, 8 levels</span></td>
          <td class="num">${fmt(f.count, 0)} pixels<br><span class="muted">${fmt(f.paqo_us, 1)} µs · colour index</span></td></tr>
    </tbody></table>
    <p class="small ${f.engines_agree ? "yes" : "no"}">${f.engines_agree ? "Both engines return exactly the same pixel list." : "Engines disagree!"}</p>
    <p class="muted small">First matches: ${f.first.map(([px, py]) => `(${px}, ${py})`).join(" ")}${f.count > f.first.length ? " …" : ""}</p>`;
  await drawOverlay();
}));

$("#view").addEventListener("change", () => busy(null, async () => {
  if (!image) return;
  const v = $("#view").value;
  const rgb = v === "original" ? image.rgb : await api(`/api/image/reconstruct?engine=${v}`, { binary: true });
  drawRGB(rgb, image.width, image.height);
  await drawOverlay();
}));

for (const id of ["#show-regions", "#show-match"]) $(id).addEventListener("change", () => busy(null, drawOverlay));

document.querySelectorAll("[data-image]").forEach((btn) => btn.addEventListener("click", () =>
  busy(btn, () => loadImage(makeExample(btn.dataset.image, Number($("#image-size").value))))));

$("#image-file").addEventListener("change", (e) => busy(null, async () => {
  const file = e.target.files[0];
  if (file) await loadImage(await fileToImage(file, Number($("#image-size").value)));
  e.target.value = "";
}));

// ---------- start ----------
busy(null, async () => {
  await refreshItems();
  await loadImage(makeExample("shapes", 256));
});

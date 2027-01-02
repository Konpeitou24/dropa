"use strict";

// ミキサー。1トラック = 1列。上のタイトルバーを引くと、好きなマスへ置ける(重なったら入れ替え)。
// まだ置いていない列は、空いているマスへ自動で並べる。
const strips = new Map();  // trackId -> 部品
let mixerRows = load("mixerRows", 2);
let carrying = null;  // タイトルバーを引いている列の id

const mixerOpen = () => $("editor").classList.contains("mixing");

function showMixer(open) {
  if (open === mixerOpen() || !project) return;
  $("editor").classList.toggle("mixing", open);
  if (open) renderMixer();
}

// ---- つまみ。value は 0〜1 ----
const toGain = (v) => 2 * v * v;  // 耳の感じ方に合わせて、下の方を細かく。真ん中より少し上が 0dB
const fromGain = (g) => Math.sqrt(g / 2);
const gainText = (g) => (g <= 0.0001 ? "-∞" : `${g >= 1 ? "+" : ""}${(20 * Math.log10(g)).toFixed(1)}`);

function slider(className, label, { vertical, reset, onInput, onCommit }) {
  const node = element("div", className);
  node.tabIndex = 0;
  node.setAttribute("role", "slider");
  node.setAttribute("aria-label", label);
  node.title = label;
  node.append(element("i", "rail"), element("i", "knob"));
  let value = 0, held = false, timer = 0;
  const show = (v) => {
    value = Math.min(1, Math.max(0, v));
    node.style.setProperty("--v", value);
    node.classList.toggle("changed", Math.abs(value - reset) > 0.001);
  };
  const set = (v) => { show(v); onInput(value); };
  node.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.preventDefault();
    const start = value, size = vertical ? node.clientHeight : node.clientWidth;
    held = true;
    node.classList.add("held");
    drag(node, event, (dx, dy) => set(start + (vertical ? -dy : dx) / size * (event.shiftKey ? 0.25 : 1)), (moved) => {
      held = false;
      node.classList.remove("held");
      if (moved) onCommit(value);
    });
  });
  const restore = () => { set(reset); onCommit(value); };
  node.addEventListener("dblclick", restore);
  node.append(resetButton(restore));
  // ホイールは止まってから確定する(元に戻すが1回で済むように)
  node.addEventListener("wheel", (event) => {
    event.preventDefault();
    set(value - Math.sign(event.deltaY) * 0.02);
    clearTimeout(timer);
    timer = setTimeout(() => onCommit(value), 300);
  }, { passive: false });
  return { node, show: (v) => { if (!held) show(v); } };
}

// ---- メーター ----
const meters = new Set();
let meterFrame = 0;

function createMeter(className) {
  const node = element("div", `meter ${className}`);
  const bar = element("i");
  node.append(bar);
  const meter = { node, bar, level: 0, target: 0 };
  meters.add(meter);
  return meter;
}

// すぐ上がって、ゆっくり下がる
let fallAt = 0;  // 前に描いた時刻。下がる速さは、画面の描き直しの速さに左右されない

function fallMeters(now) {
  const fall = 0.86 ** (fallAt ? Math.min(100, now - fallAt) / (1000 / 60) : 1);
  fallAt = now;
  let busy = false;
  for (const meter of meters) {
    meter.level = Math.max(meter.target, meter.level * fall);
    meter.target = 0;
    if (meter.level < 0.002) meter.level = 0;
    else busy = true;
    const db = meter.level ? 20 * Math.log10(meter.level) : -60;
    meter.bar.style.setProperty("--level", Math.min(1, Math.max(0, 1 + db / -kFloorDb)));  // 縦横どちらのメーターも使う
  }
  meterFrame = busy ? requestAnimationFrame(fallMeters) : 0;
  if (!busy) fallAt = 0;
}

// メーターとランプは、左右で1組
const createPair = (className) => ({ meters: [createMeter(className), createMeter(className)], lamps: [createLamp(), createLamp()] });

function feedPair({ meters: bars, lamps: lights }, levels, peaks) {
  bars.forEach((meter, side) => {
    meter.target = levels?.[side] ?? 0;
    lightLamp(lights[side], peaks?.[side] ?? 0);
  });
}

function removePair(pair) {
  for (const meter of pair.meters) meters.delete(meter);
}

// ランプ2本は寄せて、メーターとは少し離す
function lampGroup(pair) {
  const node = element("div", "lamps");
  node.append(...pair);
  return node;
}

function renderMeters({ tracks, master, truePeak }) {
  project?.tracks.forEach((track, i) => {
    const strip = strips.get(track.id);
    if (strip) feedPair(strip, tracks[i], truePeak?.tracks[i]);
  });
  feedPair(masterStrip, master, truePeak?.master);
  feedPair(masterStrip.row, master, truePeak?.master);
  if (!meterFrame) meterFrame = requestAnimationFrame(fallMeters);
}

// ---- 列 ----
function createStrip(id) {
  const node = element("div", "strip");
  const title = element("div", "strip-title");
  const name = element("span");
  title.append(icon("grip"), name);
  title.title = t("mixer.move");

  const strip = { id, node, name, settings: null };
  const send_ = (commit) => send({ type: "setChannel", id, ...strip.settings, commit });
  const change = (patch, commit) => {
    Object.assign(strip.settings, patch);
    showSettings_(strip);
    send_(commit);
  };
  strip.pan = slider("pan", t("mixer.pan"), {
    vertical: false, reset: 0.5,
    onInput: (v) => change({ pan: Math.abs(v - 0.5) < 0.03 ? 0 : v * 2 - 1 }, false),
    onCommit: () => send_(true),
  });
  strip.fader = slider("fader", t("mixer.volume"), {
    vertical: true, reset: fromGain(1),
    onInput: (v) => change({ volume: toGain(v) }, false),
    onCommit: () => send_(true),
  });
  const toggle = (key, label, text) => {
    const button = element("button", `toggle ${key}`, text);
    button.type = "button";
    button.title = label;
    button.addEventListener("click", () => change({ [key]: !strip.settings[key] }, true));
    return button;
  };
  strip.mute = toggle("mute", t("mixer.mute"), "M");
  strip.solo = toggle("solo", t("mixer.solo"), "S");
  const toggles = element("div", "toggles");
  strip.fx = effectFxButton(id);
  toggles.append(strip.mute, strip.solo, strip.fx);
  Object.assign(strip, createPair(""));
  const level = element("div", "level");
  level.append(strip.fader.node, ...strip.meters.map((meter) => meter.node), lampGroup(strip.lamps));
  strip.db = element("output", "db");
  node.append(title, strip.pan.node, toggles, level, strip.db);
  title.addEventListener("pointerdown", (event) => carry(strip, event));
  return strip;
}

function showSettings_(strip) {
  const s = strip.settings;
  strip.fader.show(fromGain(s.volume));
  strip.pan.show((s.pan + 1) / 2);
  strip.db.textContent = gainText(s.volume);
  strip.mute.setAttribute("aria-pressed", String(s.mute));
  strip.solo.setAttribute("aria-pressed", String(s.solo));
  const soloing = [...strips.values()].some((other) => other.settings?.solo);
  for (const other of strips.values()) {
    other.node.classList.toggle("silent", !!other.settings && (other.settings.mute || (soloing && !other.settings.solo)));
  }
}

// ---- マス ----
// マスの幅は、表示幅をちょうど割り切る大きさにする(端に数pxのはみ出しを作らない)
const visibleColumns = () => Math.max(1, Math.round($("board").clientWidth / (7.5 * parseFloat(getComputedStyle(document.documentElement).fontSize))));

// 各トラックのマスを決める。置いてある列を先に、残りは左上から横へ詰める
function layout() {
  const places = new Map(), used = new Set();
  const channels = project.tracks.filter((track) => !track.automation);  // 線のトラックは、列を持たない
  const take = (id, column, row) => { places.set(id, { column, row }); used.add(`${column}:${row}`); };
  for (const track of channels) {
    if (track.column >= 0 && track.row >= 0 && track.row < mixerRows && !used.has(`${track.column}:${track.row}`)) {
      take(track.id, track.column, track.row);
    }
  }
  const columns = Math.max(visibleColumns(), Math.ceil(channels.length / mixerRows));
  let index = 0;
  for (const track of channels) {
    if (places.has(track.id)) continue;
    let column, row;
    do {
      row = Math.floor(index / columns);
      column = index % columns;
      if (row >= mixerRows) { column = columns + Math.floor((index - columns * mixerRows) / mixerRows); row = index % mixerRows; }
      index++;
    } while (used.has(`${column}:${row}`));
    take(track.id, column, row);
  }
  return places;
}

function placeCell(node, { column, row }) {
  node.style.setProperty("--column", column);
  node.style.setProperty("--row", row);
}

function fitBoard(places) {
  $("cells").style.setProperty("--cell", `${Math.floor($("board").clientWidth / visibleColumns())}px`);
  const last = Math.max(-1, ...[...places.values()].map((p) => p.column));
  $("cells").style.setProperty("--columns", Math.max(visibleColumns(), last + (carrying === null ? 1 : 2)));
  $("board").style.setProperty("--rows", mixerRows);
}

function renderMixer() {
  if (!mixerOpen() || !project || carrying !== null) return;
  const channels = project.tracks.filter((track) => !track.automation);
  const alive = new Set(channels.map((track) => track.id));
  for (const [id, strip] of strips) {
    if (alive.has(id)) continue;
    strips.delete(id);
    removePair(strip);
    leave(strip.node, [{ opacity: 1, transform: "none" }, { opacity: 0, transform: "scale(0.85)" }]);
  }
  const places = layout();
  fitBoard(places);
  for (const track of channels) {
    let strip = strips.get(track.id);
    const fresh = !strip;
    if (fresh) {
      strip = createStrip(track.id);
      strips.set(track.id, strip);
      $("cells").append(strip.node);
    }
    strip.name.textContent = trackName(track);
    strip.settings = { volume: track.volume, pan: track.pan, mute: track.mute, solo: track.solo };
    const put = () => placeCell(strip.node, places.get(track.id));
    if (fresh) jump(strip.node, put);
    else put();
    strip.place = places.get(track.id);
  }
  for (const strip of strips.values()) showSettings_(strip);
  renderMaster();
  renderEffects();
  $("row-count").textContent = t("mixer.rows", mixerRows);
}

// タイトルバーを引いて動かす。行き先は影で示し、そこにいる列は先によけて入れ替わる
function carry(strip, event) {
  if (event.button !== 0) return;
  event.preventDefault();
  const places = new Map([...strips].map(([id, s]) => [id, s.place]));
  const from = strip.place;
  const width = strip.node.offsetWidth, height = strip.node.offsetHeight;
  const x = strip.node.offsetLeft, y = strip.node.offsetTop;
  const ghost = $("ghost");
  let to = from, other = null;
  drag(event.currentTarget, event, (dx, dy) => {
    if (carrying === null) {
      carrying = strip.id;
      fitBoard(places);
      strip.node.classList.add("carried");
      ghost.hidden = false;
      jump(ghost, () => placeCell(ghost, from));
    }
    const columns = Number($("cells").style.getPropertyValue("--columns"));
    const left = Math.min((columns - 1) * width, Math.max(0, x + dx));
    const top = Math.min((mixerRows - 1) * height, Math.max(0, y + dy));
    strip.node.style.translate = `${left - x}px ${top - y}px`;
    to = { column: Math.round(left / width), row: Math.round(top / height) };
    placeCell(ghost, to);
    const next = [...strips.values()].find((s) => s !== strip && s.place.column === to.column && s.place.row === to.row);
    if (next !== other) {
      if (other) placeCell(other.node, other.place);
      other = next;
      if (other) placeCell(other.node, from);
    }
  }, (moved) => {
    if (!moved || carrying === null) return;
    // 置き場所を確定し、いま居る位置から行き先へ滑り込ませる
    const before = strip.node.getBoundingClientRect();
    strip.node.style.translate = "";
    jump(strip.node, () => placeCell(strip.node, to));
    const after = strip.node.getBoundingClientRect();
    animate(strip.node, [{ transform: `translate(${before.x - after.x}px, ${before.y - after.y}px)` }, { transform: "none" }], 220);
    strip.node.classList.remove("carried");
    ghost.hidden = true;
    places.set(strip.id, to);
    if (other) places.set(other.id, from);
    for (const [id, place] of places) strips.get(id).place = place;
    carrying = null;
    // 全部の位置を保存する(窓の大きさが変わっても並びが崩れないように)
    send({ type: "placeStrips", strips: [...places].map(([id, p]) => [id, p.column, p.row]) });
  });
}

function setMixerRows(count) {
  mixerRows = Math.min(3, Math.max(1, count));
  store("mixerRows", mixerRows);
  renderMixer();
}

// ---- 全体の音量 ----
const masterStrip = {};

// ミキサーの列と、トラックリストの下の行は、同じ値を出す
function renderMaster() {
  if (!project) return;
  masterStrip.fader.show(fromGain(project.master ?? 1));
  for (const db of [masterStrip.db, masterStrip.rowDb]) db.textContent = gainText(project.master ?? 1);
}

function buildMixer() {
  const send_ = (v, commit) => {
    for (const db of [masterStrip.db, masterStrip.rowDb]) db.textContent = gainText(toGain(v));
    send({ type: "setMaster", volume: toGain(v), commit });
  };
  masterStrip.row = createPair("flat");
  masterStrip.rowDb = document.querySelector("#master-track .db");
  const bars = element("div", "bars");
  bars.append(...masterStrip.row.meters.map((meter) => meter.node));
  const rowLamps = lampGroup(masterStrip.row.lamps);
  rowLamps.classList.add("row-lamps");
  document.querySelector("#master-track .track-head").append(bars, rowLamps);
  masterStrip.fader = slider("fader", t("mixer.master"), {
    vertical: true, reset: fromGain(1), onInput: (v) => send_(v, false), onCommit: (v) => send_(v, true),
  });
  Object.assign(masterStrip, createPair(""));
  masterStrip.db = element("output", "db");
  const level = element("div", "level");
  level.append(masterStrip.fader.node, ...masterStrip.meters.map((meter) => meter.node), lampGroup(masterStrip.lamps));
  $("master").append(element("div", "strip-title", t("mixer.master")), level, masterStrip.db);

  $("rows-less").addEventListener("click", () => setMixerRows(mixerRows - 1));
  $("rows-more").addEventListener("click", () => setMixerRows(mixerRows + 1));
  new ResizeObserver(() => renderMixer()).observe($("board"));
}
buildMixer();

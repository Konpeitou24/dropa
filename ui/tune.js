"use strict";

// ---- 録った音の音程を直す欄。ピアノロールと同じ場所に、フォーカスした範囲を出す ----
// 声は音ごとの塊と音程の線。高さはマス目に丸めず、そのまま出す
const takes = new Map();  // "トラック:番号" → 解析の結果
const asked = new Set();
const chosen = new Set();  // 選んだ塊 "トラック:番号:塊"
let tuneView = null;       // 描いた塊の場所と、縦の範囲
let tuneDrag = null;

// C++ の targetPitch と同じ: はっきりした半音は活かし、迷う高さはキーの音階かブルーノートへ
const kAllowed = [1, 0, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1];
function targetPitch(pitch, key) {
  const near = Math.round(pitch);
  if (Math.abs(pitch - near) <= 0.3) return near;
  let best = near, gap = 99;
  for (let n = near - 2; n <= near + 2; n++) {
    if (kAllowed[(((n - key) % 12) + 12) % 12] && Math.abs(pitch - n) < gap) [best, gap] = [n, Math.abs(pitch - n)];
  }
  return best;
}
const tunedCenter = (note) => {
  const moved = note.center + note.shift;
  return moved + (targetPitch(moved, note.key) - moved) * note.correct;
};

// フォーカスに掛かっている録音
const clipsInFocus = (track) => (track.clips ?? []).map(([start, beats, sample], index) => ({ start, beats, sample, index, key: `${track.id}:${index}` }))
  .filter((c) => c.start < focus.to && c.start + c.beats > focus.from);

function renderTune(track) {
  const bars = element("span", "roll-bars");
  const first = focus.from / 4 + 1, last = focus.to / 4;
  bars.append(element("small", "", t("roll.bar")), element("b", "", first === last ? `${first}` : `${first}–${last}`));
  $("roll-name").replaceChildren(element("span", "roll-track", trackName(track)), bars);
  $("roll").dataset.color = (track.id - 1) % 6;
  for (const clip of clipsInFocus(track)) {
    if (takes.get(clip.key)?.sample === clip.sample || asked.has(clip.sample)) continue;
    asked.add(clip.sample);
    send({ type: "pitch", id: track.id, index: clip.index });
  }
  drawTune();
}

function receivePitch(data) {
  takes.set(`${data.id}:${data.index}`, data);
  asked.delete(data.sample);
  if (tuning()) drawTune();
}

const tuning = () => rollOpen() && !!rollTrack()?.audio;

// 今見えている塊
function shownNotes() {
  const track = rollTrack(), out = [];
  for (const clip of clipsInFocus(track)) {
    const take = takes.get(clip.key);
    if (!take) continue;
    const beatOf = (frame) => clip.start + (frame * take.hop * project.bpm) / 60;
    take.notes.forEach((note, i) => {
      if (beatOf(note.to) > focus.from && beatOf(note.from) < focus.to) out.push({ clip, take, note, id: `${clip.key}:${i}`, beatOf });
    });
  }
  return out;
}

// つまみと操作の相手: 選んだ塊。選んでいなければ、見えている全部
function targets() {
  const all = shownNotes(), picked = all.filter((s) => chosen.has(s.id));
  return picked.length ? picked : all;
}

function sizeCanvas(canvas) {
  const ratio = devicePixelRatio || 1, width = canvas.clientWidth, height = canvas.clientHeight;
  canvas.width = Math.round(width * ratio);
  canvas.height = Math.round(height * ratio);
  const pen = canvas.getContext("2d");
  pen.scale(ratio, ratio);
  return { pen, width, height };
}

function drawTune() {
  if (!tuning()) return;
  const { pen, width, height } = sizeCanvas($("tune-view"));
  const keys = sizeCanvas($("tune-keys"));
  if (!width || !height) return;
  const shown = shownNotes();
  // 縦の範囲は、歌っている高さに合わせる(引いている間は動かさない)
  let { low, high } = tuneDrag && tuneView ? tuneView : { low: 55, high: 72 };
  if (!tuneDrag && shown.length) {
    const centers = shown.flatMap((s) => [s.note.center, tunedCenter(s.note)]);
    low = Math.floor(Math.min(...centers)) - 3;
    high = Math.ceil(Math.max(...centers)) + 3;
    const spare = Math.max(0, 14 - (high - low));
    low -= Math.floor(spare / 2);
    high += Math.ceil(spare / 2);
  }
  const row = height / (high - low);
  const y = (pitch) => (high - pitch - 0.5) * row;
  const x = (beat) => ((beat - focus.from) / (focus.to - focus.from)) * width;
  const style = getComputedStyle($("roll"));
  const color = style.getPropertyValue("--tc").trim() || style.getPropertyValue("--accent").trim();
  const text = style.getPropertyValue("color");

  for (let pitch = low; pitch < high; pitch++) {
    const black = [1, 3, 6, 8, 10].includes(((pitch % 12) + 12) % 12);
    pen.fillStyle = text;
    pen.globalAlpha = black ? 0.02 : 0.06;
    pen.fillRect(0, y(pitch) - row / 2, width, row - 1);
    keys.pen.fillStyle = text;
    keys.pen.globalAlpha = black ? 0.08 : 0.24;
    keys.pen.fillRect(0, y(pitch) - row / 2, keys.width - (black ? keys.width * 0.35 : 2), row - 1);
    if (((pitch % 12) + 12) % 12 === 0) {
      keys.pen.globalAlpha = 0.9;
      keys.pen.font = `${Math.min(12, row)}px sans-serif`;
      keys.pen.textBaseline = "middle";
      keys.pen.fillText(`C${Math.floor(pitch / 12) - 1}`, keys.width - 26, y(pitch));
    }
  }
  pen.fillStyle = text;
  for (let beat = focus.from; beat <= focus.to; beat++) {
    pen.globalAlpha = beat % 4 === 0 ? 0.3 : 0.1;
    pen.fillRect(Math.round(x(beat)), 0, 1, height);
    if (beat % 4 === 0 && beat < focus.to) {
      pen.globalAlpha = 0.6;
      pen.font = "11px sans-serif";
      pen.fillText(String(beat / 4 + 1), x(beat) + 4, 12);
    }
  }

  const boxes = [];
  for (const { take, note, id, beatOf } of shown) {
    const center = tunedCenter(note), left = x(beatOf(note.from)), right = x(beatOf(note.to));
    const box = { id, x: left, y: y(center) - row * 0.45, width: Math.max(3, right - left - 1), height: row * 0.9 };
    boxes.push(box);
    pen.beginPath();
    pen.roundRect(box.x, box.y, box.width, box.height, Math.min(6, row / 3));
    pen.fillStyle = color;
    pen.globalAlpha = chosen.has(id) ? 0.75 : 0.4;
    pen.fill();
    pen.globalAlpha = 1;
    pen.strokeStyle = chosen.has(id) ? "#fff" : color;
    pen.lineWidth = chosen.has(id) ? 2 : 1;
    pen.stroke();
    // 音程の線。直した所は、元の線も薄く残す
    const line = (pitchAt, alpha, width_) => {
      pen.beginPath();
      let down = false;
      for (let f = note.from; f < note.to; f++) {
        const p = take.pitch[f];
        if (!(p > 0) || Math.abs(p - note.center) >= 3) { down = false; continue; }
        pen[down ? "lineTo" : "moveTo"](x(beatOf(f + 0.5)), y(pitchAt(p)));
        down = true;
      }
      pen.globalAlpha = alpha;
      pen.lineWidth = width_;
      pen.strokeStyle = text;
      pen.stroke();
    };
    const changed = note.shift || note.correct || note.flat;
    if (changed) line((p) => p, 0.28, 1);
    line((p) => center + (p - note.center) * (1 - note.flat), 0.95, 1.6);
  }
  pen.globalAlpha = 1;
  if (tuneDrag?.band) {
    const [a, b] = tuneDrag.band;
    pen.fillStyle = color;
    pen.globalAlpha = 0.18;
    pen.fillRect(Math.min(a, b), 0, Math.abs(b - a), height);
    pen.globalAlpha = 1;
  }
  tuneView = { low, high, row, boxes };
  showTuneKnobs();
}

function showTuneKnobs() {
  const first = targets()[0]?.note;
  for (const name of ["correct", "flat"]) {
    const input = $(`tune-${name}`), value = Math.round((first?.[name] ?? 0) * 100);
    input.disabled = !first;
    if (document.activeElement !== input || !tuneDrag) input.value = value;
    input.style.setProperty("--filled", `${input.value}%`);
    input.parentNode.querySelector("b").textContent = `${input.value}%`;
  }
}

// 直した塊のある録音ごとに、直し方をまとめて渡す
function commitTunes(changed) {
  const track = rollTrack();
  for (const clip of new Set(changed.map((s) => s.clip))) {
    const take = takes.get(clip.key);
    const tunes = take.notes.map((n, note) => ({ note, shift: n.shift, correct: n.correct, flat: n.flat }))
      .filter((n) => n.shift || n.correct || n.flat);
    send({ type: "setTune", id: track.id, index: clip.index, tunes });
  }
}

const noteAt = (px, py) => tuneView?.boxes.find((b) => px >= b.x && px <= b.x + b.width && py >= b.y - 3 && py <= b.y + b.height + 3);

function pressTune(event) {
  if (event.button !== 0 || !tuneView) return;
  const view = $("tune-view"), bounds = view.getBoundingClientRect();
  const px = event.clientX - bounds.left, py = event.clientY - bounds.top;
  const hit = noteAt(px, py), add = event.ctrlKey || event.shiftKey;
  view.setPointerCapture(event.pointerId);
  if (hit) {
    if (add) chosen.has(hit.id) ? chosen.delete(hit.id) : chosen.add(hit.id);
    else if (!chosen.has(hit.id)) { chosen.clear(); chosen.add(hit.id); }
    const moving = shownNotes().filter((s) => chosen.has(s.id));
    tuneDrag = { y: py, moving, from: moving.map((s) => s.note.shift), moved: false };
  } else {
    if (!add) chosen.clear();
    tuneDrag = { band: [px, px], before: new Set(chosen) };
  }
  drawTune();
}

function moveTune(event) {
  const bounds = $("tune-view").getBoundingClientRect();
  const px = event.clientX - bounds.left, py = event.clientY - bounds.top;
  if (!tuneDrag) return void ($("tune-view").style.cursor = noteAt(px, py) ? "ns-resize" : "");
  if (tuneDrag.band) {
    tuneDrag.band[1] = px;
    const a = Math.min(...tuneDrag.band), b = Math.max(...tuneDrag.band);
    chosen.clear();
    for (const id of tuneDrag.before) chosen.add(id);
    if (b - a > 3) for (const box of tuneView.boxes) if (box.x < b && box.x + box.width > a) chosen.add(box.id);
  } else {
    const delta = (tuneDrag.y - py) / tuneView.row;  // 半音。吸着させない
    tuneDrag.moved ||= Math.abs(tuneDrag.y - py) > 2;
    if (tuneDrag.moved) tuneDrag.moving.forEach((s, i) => { s.note.shift = tuneDrag.from[i] + delta; });
  }
  drawTune();
}

function releaseTune() {
  const drag = tuneDrag;
  tuneDrag = null;
  if (drag?.moved) commitTunes(drag.moving);
  drawTune();
}

for (const name of ["correct", "flat"]) {
  const input = $(`tune-${name}`);
  input.addEventListener("input", () => {
    for (const s of targets()) s.note[name] = Number(input.value) / 100;
    drawTune();
  });
  input.addEventListener("change", () => commitTunes(targets()));
}
$("tune-view").addEventListener("pointerdown", pressTune);
$("tune-view").addEventListener("pointermove", moveTune);
$("tune-view").addEventListener("pointerup", releaseTune);
$("tune-view").addEventListener("pointercancel", releaseTune);
// 2回押すと、その塊だけ元の高さに戻す
$("tune-view").addEventListener("dblclick", (event) => {
  const bounds = $("tune-view").getBoundingClientRect();
  const hit = noteAt(event.clientX - bounds.left, event.clientY - bounds.top);
  const found = hit && shownNotes().find((s) => s.id === hit.id);
  if (!found) return;
  Object.assign(found.note, { shift: 0, correct: 0, flat: 0 });
  commitTunes([found]);
  drawTune();
});
new ResizeObserver(() => drawTune()).observe($("tune"));

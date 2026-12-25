"use strict";

// ピアノロール。太い線が小節、中くらいの線が拍、細い線が16分。
//   空きを押す: ノートを置く(そのまま右へ引くと長くなる)
//   ノートをドラッグ: 移動 / 右端をドラッグ: 長さ / 右クリックか Delete: 消す
const kLowPitch = 36, kHighPitch = 96, kStep = 0.25;
let notes = [];     // 表示中の範囲で始まるノート [pitch, start(範囲の先頭から), length]
let selectedNote = -1;
let noteLength = 0.5;  // 次に置く長さ(最後に使った長さを引き継ぐ)
let shown = "";     // 今表示している範囲(変わった時だけ選択を外す)

const rollOpen = () => !$("roll").hidden;
const rollTrack = () => project?.tracks.find((t) => t.id === focus?.track);
const rollLength = () => focus.to - focus.from;
const isBlackKey = (pitch) => [1, 3, 6, 8, 10].includes(pitch % 12);
const snap = (beat) => Math.floor(beat / kStep + 1e-6) * kStep;

function openRoll() {
  const wasClosed = !rollOpen();
  const key = `${focus.track}:${focus.from}:${focus.to}`;
  if (key !== shown) selectedNote = -1;
  shown = key;
  $("roll").hidden = false;
  renderRoll();
  $("tracks").querySelector(".track.selected")?.scrollIntoView({ block: "nearest" });
  if (!wasClosed) return;  // 範囲を選び直しても、縦の位置はそのまま
  const middle = notes.length ? notes.reduce((sum, n) => sum + n[0], 0) / notes.length : 60;
  const scroller = $("roll-scroll");
  scroller.scrollTop = ((kHighPitch - middle + 0.5) / (kHighPitch - kLowPitch + 1)) * scroller.scrollHeight - scroller.clientHeight / 2;
}

function closeRoll() {
  selectedNote = -1;
  shown = "";
  $("roll").hidden = true;
  clearFocus();
}

// 曲の状態が変わるたびに描き直す
function renderRoll() {
  if (!rollOpen()) return;
  const track = rollTrack();
  if (!track) return closeRoll();
  const length = rollLength();
  notes = track.notes.filter((n) => n[1] >= focus.from && n[1] < focus.to).map(([p, s, l]) => [p, s - focus.from, l]);
  const firstBar = focus.from / 4 + 1, lastBar = focus.to / 4;
  const bars = firstBar === lastBar ? t("roll.bar", firstBar) : t("roll.bars", firstBar, lastBar);
  $("roll-name").textContent = `${trackName(track)} ・ ${bars}`;
  const grid = $("grid");
  grid.style.setProperty("--beats", length);
  grid.classList.toggle("long", length > 32);  // 長い時は16分の線を省く

  const lines = [];
  for (let step = 0; step <= length / kStep; step++) {  // 両端も小節の太線
    const beat = step * kStep;
    const line = element("i", beat % 4 === 0 ? "line bar-line" : beat % 1 === 0 ? "line beat-line" : "line step-line");
    line.style.left = `${(beat / length) * 100}%`;
    lines.push(line);
  }
  $("grid-lines").replaceChildren(...lines);
  renderNotes();
  moveRollHead();
}

function placeNote(node, [pitch, start, length]) {
  node.style.left = `${(start / rollLength()) * 100}%`;
  node.style.width = `${(Math.min(length, rollLength() - start) / rollLength()) * 100}%`;
  node.style.setProperty("--row", kHighPitch - pitch);
}

function renderNotes() {
  // 範囲より前から続いている音は、薄く出して知らせる(編集はその小節をフォーカスする)
  const carried = rollTrack().notes.filter((n) => n[1] < focus.from && n[1] + n[2] > focus.from).map(([p, s, l]) => {
    const node = element("div", "note carried");
    placeNote(node, [p, 0, s + l - focus.from]);
    return node;
  });
  $("notes").replaceChildren(...carried, ...notes.map((note, i) => {
    const node = element("div", i === selectedNote ? "note selected" : "note");
    node.dataset.index = i;
    node.append(element("i", "grip"));
    placeNote(node, note);
    return node;
  }));
}

const sendNotes = () => send({ type: "setNotes", track: focus.track, from: focus.from, to: focus.to,
  notes: notes.map(([p, s, l]) => [p, focus.from + s, l]) });

function deleteNote(index) {
  notes.splice(index, 1);
  selectedNote = -1;
  renderNotes();
  sendNotes();
}

function onGridPointer(event) {
  if (!rollOpen()) return;
  const length = rollLength();
  const grid = $("grid"), box = grid.getBoundingClientRect();
  const rowHeight = box.height / (kHighPitch - kLowPitch + 1);
  const beatWidth = box.width / length;
  let node = event.target.closest(".note:not(.carried)");
  if (event.button === 2) {
    if (node) deleteNote(Number(node.dataset.index));
    return;
  }
  if (event.button !== 0) return;
  event.preventDefault();

  let resizing = event.target.classList.contains("grip");
  const created = !node;
  if (created) {
    const start = Math.max(0, snap((event.clientX - box.x) / beatWidth));
    const pitch = kHighPitch - Math.floor((event.clientY - box.y) / rowHeight);
    notes.push([pitch, start, Math.min(noteLength, length - start)]);
    selectedNote = notes.length - 1;
    resizing = true;
  } else {
    selectedNote = Number(node.dataset.index);
  }
  renderNotes();
  node = $("notes").querySelector(`[data-index="${selectedNote}"]`);
  if (!node) return;

  const note = notes[selectedNote], [pitch, start, noteWidth] = note;
  let changed = created;
  drag(grid, event, (dx, dy) => {
    const steps = Math.round(dx / beatWidth / kStep) * kStep;
    if (resizing) {
      note[2] = Math.min(length - start, Math.max(kStep, noteWidth + steps));
    } else {
      note[0] = Math.min(kHighPitch, Math.max(kLowPitch, pitch - Math.round(dy / rowHeight)));
      note[1] = Math.min(length - kStep, Math.max(0, start + steps));
    }
    placeNote(node, note);
    changed = true;
  }, () => {
    if (resizing) noteLength = note[2];
    if (changed) sendNotes();
  });
}

// ピアノロール内の再生バー
function moveRollHead(songBeat) {
  if (!rollOpen() || !focus) return;
  const at = songBeat === undefined ? -1 : (songBeat - focus.from) / rollLength();
  $("roll-head").hidden = !(at >= 0 && at < 1);
  $("roll-head").style.left = `${at * 100}%`;
}

// フォーカスの終わりを1小節ずつ動かす
function resizeFocus(delta) {
  const to = focus.to + delta * 4;
  if (to <= focus.from) return;
  setFocus(focus.track, focus.from, to);
  openRoll();
}

// 鍵盤と段を一度だけ作る
function buildRoll() {
  const keys = [], rows = [];
  for (let pitch = kHighPitch; pitch >= kLowPitch; pitch--) {
    const kind = `${isBlackKey(pitch) ? " black" : ""}${pitch % 12 === 0 ? " c" : ""}${pitch % 12 === 5 ? " f" : ""}`;
    keys.push(element("div", `key${kind}`, pitch % 12 === 0 ? `C${pitch / 12 - 1}` : ""));
    rows.push(element("div", `pitch-row${kind}`));
  }
  $("keys").replaceChildren(...keys);
  $("rows").replaceChildren(...rows);
  $("grid").addEventListener("pointerdown", onGridPointer);
  $("grid").addEventListener("contextmenu", (event) => event.preventDefault());
  $("roll-close").addEventListener("click", () => runCommand("roll.close"));
  $("roll-shorter").addEventListener("click", () => resizeFocus(-1));
  $("roll-longer").addEventListener("click", () => resizeFocus(1));
}
buildRoll();

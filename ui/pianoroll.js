"use strict";

// ピアノロール。太い線が小節、中くらいの線が拍、細い線が16分。
//   空きを押す: ノートを置く(そのまま右へ引くと長くなる)
//   ノートをドラッグ: 移動 / 右端をドラッグ: 長さ / 右クリックか Delete: 消す
const kLowPitch = 36, kHighPitch = 96, kStep = 0.25;
let roll = null;  // { track, clip } 開いている枠
let notes = [];
let selectedNote = -1;
let noteLength = 0.5;  // 次に置く長さ(最後に使った長さを引き継ぐ)

const rollTarget = () => {
  const track = project?.tracks.find((t) => t.id === roll?.track);
  return { track, clip: track?.clips.find((c) => c.id === roll.clip) };
};
const isBlackKey = (pitch) => [1, 3, 6, 8, 10].includes(pitch % 12);
const snap = (beat) => Math.floor(beat / kStep + 1e-6) * kStep;

function openRoll(track, clip) {
  roll = { track, clip };
  selectedNote = -1;
  $("roll").hidden = false;
  renderRoll();
  // 置いてあるノート(無ければ C4)が中央に来るようにする
  const middle = notes.length ? notes.reduce((sum, n) => sum + n[0], 0) / notes.length : 60;
  const scroller = $("roll-scroll");
  scroller.scrollTop = ((kHighPitch - middle + 0.5) / (kHighPitch - kLowPitch + 1)) * scroller.scrollHeight - scroller.clientHeight / 2;
}

function closeRoll() {
  roll = null;
  selectedNote = -1;
  $("roll").hidden = true;
}

// 曲の状態が変わるたびに描き直す
function renderRoll() {
  if (!roll) return;
  const { track, clip } = rollTarget();
  if (!clip) return closeRoll();
  notes = clip.notes.map((n) => [...n]);
  $("roll-name").textContent = `${track.name || t("track.placeholder", track.id)} ・ ${t("roll.bars", clip.length / 4)}`;
  const grid = $("grid");
  grid.style.setProperty("--beats", clip.length);
  grid.classList.toggle("long", clip.length > 32);  // 長い時は16分の線を省く

  const lines = [];
  for (let step = 0; step <= clip.length / kStep; step++) {  // 両端も小節の太線
    const beat = step * kStep;
    const line = element("i", beat % 4 === 0 ? "line bar-line" : beat % 1 === 0 ? "line beat-line" : "line step-line");
    line.style.left = `${(beat / clip.length) * 100}%`;
    lines.push(line);
  }
  $("grid-lines").replaceChildren(...lines);
  renderNotes();
  moveRollHead();
}

function placeNote(node, [pitch, start, length]) {
  const { clip } = rollTarget();
  node.style.left = `${(start / clip.length) * 100}%`;
  node.style.width = `${(Math.min(length, clip.length - start) / clip.length) * 100}%`;
  node.style.setProperty("--row", kHighPitch - pitch);
}

function renderNotes() {
  const { clip } = rollTarget();
  $("notes").replaceChildren(...notes.flatMap((note, i) => {
    if (note[1] >= clip.length) return [];
    const node = element("div", i === selectedNote ? "note selected" : "note");
    node.dataset.index = i;
    node.append(element("i", "grip"));
    placeNote(node, note);
    return [node];
  }));
}

const sendNotes = () => send({ type: "setNotes", track: roll.track, clip: roll.clip, notes });

function deleteNote(index) {
  notes.splice(index, 1);
  selectedNote = -1;
  renderNotes();
  sendNotes();
}

function onGridPointer(event) {
  if (!roll) return;
  const { clip } = rollTarget();
  const grid = $("grid"), box = grid.getBoundingClientRect();
  const rowHeight = box.height / (kHighPitch - kLowPitch + 1);
  const beatWidth = box.width / clip.length;
  let node = event.target.closest(".note");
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
    notes.push([pitch, start, Math.min(noteLength, clip.length - start)]);
    selectedNote = notes.length - 1;
    resizing = true;
  } else {
    selectedNote = Number(node.dataset.index);
  }
  renderNotes();
  node = $("notes").querySelector(`[data-index="${selectedNote}"]`);
  if (!node) return;

  const note = notes[selectedNote], [pitch, start, length] = note;
  let changed = created;
  drag(grid, event, (dx, dy) => {
    const steps = Math.round(dx / beatWidth / kStep) * kStep;
    if (resizing) {
      note[2] = Math.min(clip.length - start, Math.max(kStep, length + steps));
    } else {
      note[0] = Math.min(kHighPitch, Math.max(kLowPitch, pitch - Math.round(dy / rowHeight)));
      note[1] = Math.min(clip.length - kStep, Math.max(0, start + steps));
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
  if (!roll) return;
  const { clip } = rollTarget();
  const at = songBeat === undefined ? -1 : (songBeat - clip.start) / clip.length;
  $("roll-head").hidden = !(at >= 0 && at < 1);
  $("roll-head").style.left = `${at * 100}%`;
}

function changeClipBars(delta) {
  const { clip } = rollTarget();
  const length = clip.length + delta * 4;
  if (length >= 4) send({ type: "editClip", track: roll.track, clip: clip.id, start: clip.start, length });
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
  $("roll-shorter").addEventListener("click", () => changeClipBars(-1));
  $("roll-longer").addEventListener("click", () => changeClipBars(1));
}
buildRoll();

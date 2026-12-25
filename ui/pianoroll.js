"use strict";

// ピアノロール。太い線が小節、中くらいの線が拍、細い線が16分。
//   空きを押して引く: 押した所からマウスの位置までのノートを置く(押すだけなら1マス)
//   ノートをドラッグ: 移動 / 右端をドラッグ: 長さ / 右クリックか Delete: 消す
const kLowPitch = 0, kHighPitch = 127, kStep = 0.25;  // MIDI の全音域(C-1〜G9)
let notes = [];     // 表示中の範囲で始まるノート [pitch, start(範囲の先頭から), length]
let selectedNote = -1;
let shown = "";     // 今表示している範囲(変わった時だけ選択を外す)

let closing = null;  // 閉じる動きの途中
const rollOpen = () => !$("roll").hidden && !closing;
const rollTrack = () => project?.tracks.find((t) => t.id === focus?.track);
const rollLength = () => focus.to - focus.from;
const isBlackKey = (pitch) => [1, 3, 6, 8, 10].includes(pitch % 12);
const snap = (beat) => Math.floor(beat / kStep + 1e-6) * kStep;

// 下から出てくる。高さを動かすので、上の一覧も一緒に滑らかに縮む
const rollFrames = () => [{ height: "0px", opacity: 0, marginTop: "0px" },
  { height: `${$("roll").offsetHeight}px`, opacity: 1, marginTop: getComputedStyle($("roll")).marginTop }];

function openRoll() {
  const wasClosed = !rollOpen();
  const key = `${focus.track}:${focus.from}`;
  const moved = key !== shown;
  if (moved) selectedNote = -1;
  shown = key;
  closing?.cancel();
  closing = null;
  const panel = $("roll");
  panel.hidden = false;
  if (moved) $("roll-scroll").scrollLeft = 0;
  if (moved) $("notes").replaceChildren();  // 別の範囲の音からは、滑らせずに入れ替える
  renderRoll();
  if (moved && !wasClosed) animate($("notes"), [{ opacity: 0, transform: "translateX(0.8rem)" }, { opacity: 1, transform: "none" }], 220);

  const scroller = $("roll-scroll");
  if (wasClosed || (moved && notes.length)) {
    const middle = notes.length ? notes.reduce((sum, n) => sum + n[0], 0) / notes.length : 60;
    const top = ((kHighPitch - middle + 0.5) / (kHighPitch - kLowPitch + 1)) * scroller.scrollHeight - scroller.clientHeight / 2;
    scroller.scrollTo({ top, behavior: wasClosed || calm.matches ? "instant" : "smooth" });
  }
  if (wasClosed) animate(panel, rollFrames(), 240);
}

function closeRoll(immediately = false) {
  selectedNote = -1;
  shown = "";
  const panel = $("roll");
  const wasOpen = rollOpen();
  if (wasOpen && !immediately) {
    closing = animate(panel, rollFrames().reverse(), 180);
    closing.finished.then(() => { panel.hidden = true; closing = null; }, () => {});
  } else if (immediately) {
    closing?.cancel();
    closing = null;
    panel.hidden = true;
  }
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

  // 線は使い回して、範囲の長さが変わる時は滑って詰まる
  const box = $("grid-lines");
  const count = length / kStep + 1;  // 両端も小節の太線
  const kept = box.querySelectorAll(".line:not(.leaving)");
  for (let step = 0; step < count; step++) {
    const beat = step * kStep;
    const kind = beat % 4 === 0 ? "line bar-line" : beat % 1 === 0 ? "line beat-line" : "line step-line";
    let line = kept[step];
    if (!line) {
      line = element("i");
      box.append(line);
      animate(line, [{ opacity: 0 }, { opacity: 1 }], 220);
    }
    line.className = kind;
    line.style.left = `${(beat / length) * 100}%`;
  }
  for (let step = count; step < kept.length; step++) leave(kept[step], [{ opacity: 1 }, { opacity: 0 }]);
  renderNotes();
  moveRollHead();
}

function placeNote(node, [pitch, start, length]) {
  node.style.left = `${(start / rollLength()) * 100}%`;
  node.style.width = `${(Math.min(length, rollLength() - start) / rollLength()) * 100}%`;
  node.style.setProperty("--row", kHighPitch - pitch);
}

const noteNodes = () => [...$("notes").querySelectorAll(".note:not(.leaving):not(.carried)")];
const popIn = (node) => animate(node, [{ opacity: 0, transform: "scale(0.6, 0.4)" }, { opacity: 1, transform: "none" }], 180);
const popOut = (node) => {
  delete node.dataset.index;
  leave(node, [{ opacity: 1, transform: "none" }, { opacity: 0, transform: "scale(0.7, 0.2)" }]);
};

function renderNotes() {
  const layer = $("notes");
  // 範囲より前から続いている音は、薄く出して知らせる(編集はその小節をフォーカスする)
  for (const node of layer.querySelectorAll(".carried")) node.remove();
  for (const [p, s, l] of rollTrack().notes.filter((n) => n[1] < focus.from && n[1] + n[2] > focus.from)) {
    const node = element("div", "note carried");
    placeNote(node, [p, 0, s + l - focus.from]);
    layer.append(node);
  }
  const { pairs, rest } = pairNodes(noteNodes(), notes);
  notes.forEach((value, i) => {
    let node = pairs[i];
    if (!node) {
      node = element("div", "note");
      node.append(element("i", "grip"));
      layer.append(node);
      jump(node, () => placeNote(node, value));
      popIn(node);
    } else {
      placeNote(node, value);
    }
    node.value = [...value];
    node.dataset.index = i;
    node.classList.toggle("selected", i === selectedNote);
  });
  for (const node of rest) popOut(node);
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
  if (event.button === 2) return erase(event);
  if (event.button !== 0) return;
  event.preventDefault();

  let resizing = event.target.classList.contains("grip");
  const created = !node;
  if (created) {
    const start = Math.max(0, snap((event.clientX - box.x) / beatWidth));
    const pitch = kHighPitch - Math.floor((event.clientY - box.y) / rowHeight);
    notes.push([pitch, start, kStep]);
    selectedNote = notes.length - 1;
    resizing = true;
  } else {
    selectedNote = Number(node.dataset.index);
  }
  renderNotes();
  node = $("notes").querySelector(`[data-index="${selectedNote}"]`);
  if (!node) return;

  // 引いている間は、ノートは指にそのままついてきて、置かれる場所を影で示す。離すと影へ滑り込む
  const note = notes[selectedNote], [pitch, start, noteWidth] = note;
  const ghost = element("div", "note ghost");
  let changed = created;
  preview(pitch);
  let heard = pitch;
  drag(grid, event, (dx, dy) => {
    if (!ghost.isConnected) {
      $("notes").prepend(ghost);
      jump(ghost, () => placeNote(ghost, note));
      node.classList.add("dragging");
    }
    const beats = dx / beatWidth;
    const steps = Math.round(beats / kStep) * kStep;
    const within = (value, low, high) => Math.min(high, Math.max(low, value));
    if (resizing) {
      // 右端はマウスの位置。影は、マウスのあるマスの終わりまで(左へ行き過ぎても1マスは残る)
      const end = (event.clientX + dx - grid.getBoundingClientRect().x) / beatWidth;
      note[2] = within(Math.ceil(end / kStep - 1e-6) * kStep - start, kStep, length - start);
      placeNote(node, [pitch, start, within(end - start, kStep, length - start)]);
    } else {
      const rows = dy / rowHeight;
      note[0] = within(pitch - Math.round(rows), kLowPitch, kHighPitch);
      note[1] = within(start + steps, 0, length - kStep);
      placeNote(node, [within(pitch - rows, kLowPitch, kHighPitch), within(start + beats, 0, length - kStep), noteWidth]);
    }
    placeNote(ghost, note);
    if (note[0] !== heard) preview(heard = note[0]);  // 高さが変わるたびに鳴らす
    changed = true;
  }, () => {
    ghost.remove();
    node.classList.remove("dragging");
    placeNote(node, note);
    node.value = [...note];
    if (changed) sendNotes();
  });
}

// ピアノロール内の再生バー
function moveRollHead(songBeat) {
  if (!rollOpen() || !focus) return;
  const at = songBeat === undefined ? -1 : (songBeat - focus.from) / rollLength();
  $("roll-head").hidden = !(at >= 0 && at < 1);
  $("roll-head").style.left = `${at * 100}%`;
  // 横に拡大している時は、再生バーが見える所へページをめくる
  if (at >= 0 && at < 1) {
    const scroller = $("roll-scroll"), width = $("grid").offsetWidth, seen = scroller.clientWidth - $("keys").offsetWidth;
    if (at * width < scroller.scrollLeft || at * width > scroller.scrollLeft + seen) scroller.scrollLeft = at * width;
  }
  // 鳴っている音と鍵盤を光らせる
  const local = songBeat === undefined ? -1 : songBeat - focus.from;
  const sounding = new Set();
  for (const node of $("notes").querySelectorAll(".note:not(.leaving):not(.ghost)")) {
    const value = node.value;
    const on = !!value && local >= value[1] && local < value[1] + value[2];
    node.classList.toggle("sounding", on);
    if (on) sounding.add(kHighPitch - value[0]);
  }
  [...$("keys").children].forEach((key, row) => key.classList.toggle("sounding", sounding.has(row)));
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

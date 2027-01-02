"use strict";

// 選んだノートへの操作: 削除 / コピー / 切り取り / 貼り付け / 複製 / 和音の予想の対象、と右ボタンの操作
let clipboard = [];  // [pitch, 先頭からの拍, length, chord, velocity, 奏法]
let clipboardSounding = false;  // MIDI ファイルから来た音(高さは鳴る高さ)

const keyOf = (note) => `${note[0]}:${focus.from + note[1]}`;  // 並び順が変わっても同じ音を指せる名前
const selectedNotes = () => notes.filter((n) => selection.has(keyOf(n)));
const hasSelection = () => rollOpen() && selectedNotes().length > 0;

function deleteSelection() {
  for (let i = notes.length - 1; i >= 0; i--) if (selection.has(keyOf(notes[i]))) notes.splice(i, 1);
  selection.clear();
  renderNotes();
  sendNotes();
}

function selectAll() {
  selection = new Set(notes.map(keyOf));
  renderNotes();
}

function copySelection() {
  const picked = selectedNotes();
  if (!picked.length) return;
  const base = Math.min(...picked.map((n) => n[1]));
  clipboard = written(picked).map(([p, s, ...rest]) => [p, s - base, ...rest]);
  clipboardSounding = false;
}

function cutSelection() {
  copySelection();
  deleteSelection();
}

// 打ち込んだ高さ(移調前)に直す。別のキーの所へ貼った時に、そのキーへ移るように
const written = (list) => list.map(([p, s, ...rest]) => [p - viewShift(rollTrack(), focus.from + s), s, ...rest]);

// 曲の拍で指定したノート(移調前の高さ)を足す。範囲の外へ出る時は、表示を小節単位で広げる
function insertNotes(added) {
  added = toRows(added).map(([p, s, ...rest]) => [p + viewShift(rollTrack(), s), s, ...rest]).filter((n) => rowOf(n[0]) >= 0);  // ドラムの段に無い高さは貼らない
  if (!added.length) return;
  const last = Math.max(...added.map((n) => n[1]));
  if (last >= focus.to) {
    setFocus(focus.track, focus.from, barStart(last) + 4);
    openRoll();
  }
  selection = new Set();
  for (const [p, s, l, c, v, x, was] of added) {
    const note = [p, s - focus.from, l, c, velOf(v), ...(x || was ? [x ?? 0] : []), ...(was ? [was] : [])];
    const same = notes.findIndex((n) => n[0] === p && n[1] === note[1]);
    if (same >= 0) notes.splice(same, 1, note);
    else notes.push(note);
    selection.add(keyOf(note));
  }
  renderNotes();
  sendNotes();
}

const pasteAt = (beat) => insertNotes(clipboard.map(([p, s, ...rest]) =>
  [p - (clipboardSounding ? viewShift(rollTrack(), beat + s) : 0), beat + s, ...rest]));

// bar: 次の小節の同じ位置へ / after: 選んだ音のすぐ後ろへ
function duplicate(kind) {
  const picked = selectedNotes();
  if (!picked.length) return;
  const first = focus.from + Math.min(...picked.map((n) => n[1]));
  const end = focus.from + Math.max(...picked.map((n) => n[1] + n[2]));
  const offset = kind === "bar" ? Math.ceil(end / 4 - 1e-6) * 4 - barStart(first) : end - first;
  insertNotes(written(picked).map(([p, s, ...rest]) => [p, focus.from + s + offset, ...rest]));
}

// 印(ノートの4番目)。仮音源: 0 = 自動で判断 / 1 = 和音の予想から外す / 2 = 必ず入れる。ドラム: 1 = 手で止める
function markChord(value) {
  for (const note of selectedNotes()) note[3] = value;
  renderNotes();
  sendNotes();
}

// ドラムのメニューの先頭は、シンバルを手で止めるかどうか
function handStopItem() {
  const cymbals = selectedNotes().filter((n) => drumPad(n[0])?.cymbal);
  const stopped = cymbals.length > 0 && cymbals.every((n) => n[3] === 1);
  return { label: t(stopped ? "menu.ring" : "menu.handStop"), icon: "hand", disabled: !cymbals.length, run: () => {
    for (const note of cymbals) note[3] = stopped ? 0 : 1;
    renderNotes();
    sendNotes();
  } };
}

function openNoteMenu(x, y, beat) {
  const none = !selectedNotes().length;
  const excluded = excludedNotes(notes.map(([p, s, l, c]) => [p, focus.from + s, l, c]));
  const allOut = !none && notes.every((n, i) => !selection.has(keyOf(n)) || excluded.has(i));
  openMenu(x, y, [
    drumRoll ? handStopItem()
      : { label: t(allOut ? "menu.chordIn" : "menu.chordOut"), icon: allOut ? "chord-on" : "chord-off", disabled: none, run: () => markChord(allOut ? 2 : 1) },
    "-",
    { label: t("menu.copy"), icon: "copy", hint: shortcutText("edit.copy"), disabled: none, run: copySelection },
    { label: t("menu.cut"), icon: "cut", hint: shortcutText("edit.cut"), disabled: none, run: cutSelection },
    { label: t("menu.paste"), icon: "paste", hint: shortcutText("edit.paste"), disabled: !clipboard.length, run: () => pasteAt(beat) },
    "-",
    { label: t("menu.dupBar"), icon: "dup-bar", hint: shortcutText("edit.duplicateBar"), disabled: none, run: () => duplicate("bar") },
    { label: t("menu.dupAfter"), icon: "dup-after", hint: shortcutText("edit.duplicate"), disabled: none, run: () => duplicate("after") },
    "-",
    { label: t("menu.delete"), icon: "trash", hint: shortcutText("edit.delete"), disabled: none, run: deleteSelection },
  ]);
}

// 右ボタン: すぐ離すとメニュー / 長押し(またはそのまま引く)で範囲選択
function rightPress(event) {
  const grid = $("grid");
  const pressed = event.target.closest(".note:not(.carried)");
  const beat = focus.from + Math.max(0, Math.min(rollLength(), pointOnGrid(event).beat));
  const start = grid.getBoundingClientRect();
  const anchor = { x: event.clientX - start.x, y: event.clientY - start.y };  // スクロールしてもずれないように、盤の中の位置で覚える
  let box = null, moved = false, at = event;
  const kept = new Set(event.ctrlKey || event.shiftKey ? selection : []);  // Ctrl / Shift は、今の選択に足す
  const draw = () => {
    const rect = grid.getBoundingClientRect();
    const x = at.clientX - rect.x, y = at.clientY - rect.y;
    const left = Math.min(anchor.x, x), top = Math.min(anchor.y, y), right = Math.max(anchor.x, x), bottom = Math.max(anchor.y, y);
    Object.assign(box.style, {
      left: `${(left / rect.width) * 100}%`, width: `${((right - left) / rect.width) * 100}%`,
      top: `${(top / rect.height) * 100}%`, height: `${((bottom - top) / rect.height) * 100}%`,
    });
    if (!moved) return;
    selection = new Set(kept);
    for (const node of noteNodes()) {
      const r = node.getBoundingClientRect();
      if (hiddenByPane(node)) continue;
      const hit = r.right > rect.x + left && r.x < rect.x + right && r.bottom > rect.y + top && r.y < rect.y + bottom;
      if (hit) selection.add(keyOf(node.value));
      node.classList.toggle("selected", hit || kept.has(keyOf(node.value)));
    }
  };
  const begin = () => {
    if (box) return;
    box = element("div", "select-box");
    grid.append(box);
    grid.classList.add("selecting");
    draw();
  };
  const timer = setTimeout(begin, 250);
  const move = (e) => {
    at = e;
    const rect = grid.getBoundingClientRect();
    moved ||= Math.hypot(e.clientX - rect.x - anchor.x, e.clientY - rect.y - anchor.y) > 4;
    if (moved) begin();
    if (box) draw();
  };
  const end = (e) => {
    clearTimeout(timer);
    grid.removeEventListener("pointermove", move);
    grid.removeEventListener("pointerup", end);
    grid.removeEventListener("pointercancel", end);
    box?.remove();
    grid.classList.remove("selecting");
    if (moved || e.type === "pointercancel") return renderNotes();
    if (pressed?.value && !selection.has(keyOf(pressed.value))) selection = new Set([keyOf(pressed.value)]);
    renderNotes();
    openNoteMenu(e.clientX, e.clientY, beat);
  };
  grid.setPointerCapture(event.pointerId);
  grid.addEventListener("pointermove", move);
  grid.addEventListener("pointerup", end);
  grid.addEventListener("pointercancel", end);
}

function clearSelection() {
  selection.clear();
  renderNotes();
}

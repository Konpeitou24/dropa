"use strict";
// ギターのトラックのピアノロール。中身はただの MIDI で、高さの帯ごとに役目がある(src/core/GuitarPlay.h)。
//   音: コード(C2〜B3)とメロディ(C4〜)。指が届かない高さは暗くする
//   弾き方: 弦・ストラム・切り替え・重ねる奏法・チョーキング(B1 より下)
const kOpenStrings = [40, 45, 50, 55, 59, 64];
const kSoundRows = Array.from({ length: 88 - 36 + 1 }, (_, i) => 88 - i);
// [高さ, 名前, 組]。上から。組の頭には区切り線を引く
const kHandRows = [[33, "s1", "string"], [31, "s2", "string"], [29, "s3", "string"], [28, "s4", "string"], [26, "s5", "string"], [24, "s6", "string"],
  [35, "strum", "strum"], [27, "pick", "hand"], [25, "finger", "hand"], [34, "ring", "mute"], [32, "bridge", "mute"], [30, "mute", "mute"],
  [23, "slide", "one"], [21, "hammer", "one"], [19, "harmonics", "one"], [17, "half", "bend"], [16, "whole", "bend"], [14, "release", "bend"], [12, "vibrato", "bend"]];
let guitarSide = load("guitarSide", "sound");  // "sound" か "hand"
let openChord = null;  // 押さえ方を選んでいるコードの始まり(拍)

const guitarRows = () => (guitarSide === "hand" ? kHandRows.map((row) => row[0]) : kSoundRows);
// 曲げる指示を音そのものに付けられるのは、弦を弾く音とメロディだけ(コードの音の値は、押さえ方の番号)
const bendable = (pitch) => pitch >= 60 || [24, 26, 28, 29, 31, 33, 35].includes(pitch);
const harmonyNotes = (track, list) => (track?.guitar ? list.filter((n) => n[0] >= 36 && n[0] < 60) : list);

function buildHandKeys() {
  $("keys").replaceChildren(...kHandRows.map(([, name, group], i) =>
    element("div", `key hand ${group}${kHandRows[i - 1]?.[2] !== group ? " head" : ""}`, t(`guitar.row.${name}`))));
  $("rows").replaceChildren(...kHandRows.map(([, , group], i) =>
    element("div", `pitch-row ${group}${kHandRows[i - 1]?.[2] !== group ? " head" : ""}${i % 2 ? " black" : ""}`)));
}

// ストラムは向きを矢印で出す
function decorateGuitarNotes(track) {
  if (!track?.guitar) return;
  for (const node of noteNodes()) {
    const [pitch, start] = node.value ?? [];
    node.classList.toggle("strum", pitch === 35);
    if (pitch === 35) node.dataset.name = Math.round((focus.from + start) * 2) % 2 ? "↑" : "↓";
    else if (guitarSide === "hand") node.dataset.name = "";
  }
}

// 押さえたまま指が届く高さ: 開放弦と、押さえている所の1つ下から4つ上まで
function reachable(shape) {
  const low = Math.max(1, Math.min(...shape.filter((f) => f > 0), 99) % 99);
  const set = new Set();
  for (const open of kOpenStrings) {
    set.add(open);
    for (let f = Math.max(0, low - 1); f <= Math.min(22, low + 4); f++) set.add(open + f);
  }
  return set;
}

function drawReach(track) {
  const box = $("reach");
  if (!track?.guitar) return box.replaceChildren();
  if (guitarSide === "hand") return box.replaceChildren(...holds(track));
  const nodes = [];
  for (const [start, end, pick, shapes] of track.frets ?? []) {
    const from = Math.max(start, focus.from), to = Math.min(end, focus.to);
    if (to <= from) continue;
    const can = reachable(shapes[pick]);
    let run = 0;
    for (let pitch = 88; pitch >= 59; pitch--) {
      const out = pitch >= 60 && !can.has(pitch + shiftAt(from));
      if (out) { run++; continue; }
      if (!run) continue;
      const node = element("div");
      node.style.left = `${((from - focus.from) / rollLength()) * 100}%`;
      node.style.width = `${((to - from) / rollLength()) * 100}%`;
      node.style.setProperty("--row", 88 - pitch - run);
      node.style.setProperty("--rows", run);
      nodes.push(node);
      run = 0;
    }
  }
  box.replaceChildren(...nodes);
}

// 切り替えが効いている区間の帯。次の切り替えまで、無ければ右端まで。前の区間の切り替えは左端から続ける
function holds(track) {
  const nodes = [];
  const percent = (beat) => (beat / rollLength()) * 100;
  for (const group of ["hand", "mute"]) {
    const peers = kHandRows.filter((row) => row[2] === group).map((row) => row[0]);
    const list = track.notes.filter((n) => peers.includes(n[0])).sort((a, b) => a[1] - b[1]);
    list.forEach((note, i) => {
      const from = Math.max(0, note[1] - focus.from);
      const to = Math.min(rollLength(), (list[i + 1]?.[1] ?? Infinity) - focus.from);
      if (to <= from) return;
      const node = element("div", "hold");
      node.style.left = `${percent(from)}%`;
      node.style.width = `${percent(to - from)}%`;
      node.style.setProperty("--row", rowOf(note[0]));
      nodes.push(node);
    });
  }
  return nodes;
}

// 指板の絵。縦が弦(左が6弦)、横線がフレット
function fretDiagram(shape) {
  const pressed = shape.filter((f) => f > 0);
  const base = !pressed.length || Math.max(...pressed) <= 4 ? 1 : Math.min(...pressed);
  const x = (s) => 18 + s * 8;
  let body = "";
  for (let i = 0; i <= 4; i++) body += `<path class="${i === 0 && base === 1 ? "nut" : ""}" d="M18 ${12 + i * 10}H58"/>`;
  for (let s = 0; s < 6; s++) body += `<path d="M${x(s)} 12V52"/>`;
  shape.forEach((f, s) => {
    if (f < 0) body += `<path class="off" d="M${x(s) - 2.5} 3.5l5 5m0 -5l-5 5"/>`;
    else if (f === 0) body += `<circle class="open" cx="${x(s)}" cy="6" r="2.6"/>`;
    else body += `<circle cx="${x(s)}" cy="${12 + (f - base) * 10 + 5}" r="3.4"/>`;
  });
  if (base > 1) body += `<text x="11" y="20">${base}</text>`;
  return `<svg viewBox="0 0 62 56">${body}</svg>`;
}

// 押さえ方を選ぶ欄。コード名を押すと、その下に開く
function drawPositions(track) {
  const pane = $("positions");
  const chord = track?.guitar && openChord !== null && (track.frets ?? []).find((c) => c[0] <= openChord + 1e-6 && openChord < c[1] - 1e-6);
  pane.hidden = !chord;
  if (!chord) return;
  const [start, , pick, shapes] = chord;
  const under = track.notes.filter((n) => n[0] >= 36 && n[0] < 60 && n[1] <= start + 1e-6 && n[1] + n[2] > start + 1e-6);
  const lowest = under.reduce((a, b) => (b[0] < a[0] ? b : a), under[0]);
  const chosen = lowest?.[5] ?? 0;
  const choose = (value) => {
    const list = track.notes.filter((n) => n[1] >= focus.from && n[1] < focus.to);
    send({ type: "setNotes", track: track.id, from: focus.from, to: focus.to,
      notes: list.map((n) => (n === lowest ? [n[0], n[1], n[2], n[3] ?? 0, n[4], value] : n)) });
  };
  const auto = element("button", "auto", t("guitar.auto"));
  auto.type = "button";
  auto.setAttribute("aria-pressed", String(!chosen));
  auto.addEventListener("click", () => choose(0));
  pane.replaceChildren(auto, ...shapes.map((shape, i) => {
    const button = element("button");
    button.type = "button";
    button.innerHTML = fretDiagram(shape);
    button.setAttribute("aria-label", shape.map((f) => (f < 0 ? "x" : f)).join(" "));
    button.setAttribute("aria-pressed", String(i === pick));
    button.addEventListener("click", () => choose(i + 1));
    return button;
  }));
}

// 曲を描き直すたびに呼ぶ
function drawGuitar() {
  const track = rollOpen() ? rollTrack() : null;
  $("roll").classList.toggle("guitar", !!track?.guitar);
  $("roll").classList.toggle("hands", !!track?.guitar && guitarSide === "hand");
  $("guitar-side").hidden = !track?.guitar;
  for (const button of $("guitar-side").children) button.setAttribute("aria-pressed", String(button.dataset.side === guitarSide));
  decorateGuitarNotes(track);
  drawReach(track);
  drawPositions(track);
}

for (const button of $("guitar-side").children) {
  button.addEventListener("click", () => {
    if (guitarSide === button.dataset.side) return;
    store("guitarSide", guitarSide = button.dataset.side);
    selection.clear();
    renderRoll();
    $("roll-scroll").scrollTop = guitarSide === "hand" ? 0 : rowTop(48);
    animate($("notes"), [{ opacity: 0 }, { opacity: 1 }], 180);
  });
}
// その高さが真ん中に来るスクロール位置
function rowTop(pitch) {
  const scroller = $("roll-scroll");
  return ((rowOf(pitch) + 0.5) / rowCount()) * scroller.scrollHeight - scroller.clientHeight / 2;
}
$("chords").addEventListener("click", (event) => {
  const node = event.target.closest(".chord");
  if (!node || !rollTrack()?.guitar) return;
  const beat = focus.from + (parseFloat(node.style.left) / 100) * rollLength();
  openChord = openChord !== null && Math.abs(openChord - beat) < 1e-6 ? null : beat;
  drawPositions(rollTrack());
});

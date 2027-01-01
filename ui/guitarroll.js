"use strict";
// ギターのトラックのピアノロール。中身はただの MIDI で、高さの帯ごとに役目がある(src/core/GuitarPlay.h)。
// 1つの画面で、上がコード(C2〜B3)とメロディ(C4〜。指が届かない高さは暗くする)。
// その下に続く欄が、弦・ストラム・切り替え・重ねる奏法・チョーキング(B1 より下)
const kOpenStrings = [40, 45, 50, 55, 59, 64];
const kSoundRows = Array.from({ length: 88 - 36 + 1 }, (_, i) => 88 - i);
// [高さ, 名前, 組]。上から。組の頭には区切り線を引く
const kHandRows = [[33, "s1", "string"], [31, "s2", "string"], [29, "s3", "string"], [28, "s4", "string"], [26, "s5", "string"], [24, "s6", "string"],
  [35, "strum", "strum"], [27, "pick", "hand"], [25, "finger", "hand"], [34, "ring", "mute"], [32, "bridge", "mute"], [30, "mute", "mute"],
  [23, "slide", "one"], [21, "hammer", "one"], [19, "harmonics", "one"], [17, "half", "bend"], [16, "whole", "bend"], [14, "release", "bend"], [12, "vibrato", "bend"]];
let openChord = null;  // 押さえ方を選んでいるコードの始まり(拍)

const guitarRows = () => [...kSoundRows, ...kHandRows.map((row) => row[0])];
const kMainRows = kSoundRows.length;  // ここから下の段は、弦と奏法の欄
const handGroup = (pitch) => (rollTrack()?.guitar ? kHandRows.find((row) => row[0] === pitch)?.[2] ?? "" : "");
// 曲げる指示を音そのものに付けられるのは、弦を弾く音とメロディだけ(コードの音の値は、押さえ方の番号)
const bendable = (pitch) => pitch >= 60 || [24, 26, 28, 29, 31, 33, 35].includes(pitch);
const harmonyNotes = (track, list) => (track?.guitar ? list.filter((n) => n[0] >= 36 && n[0] < 60) : list);

// 下の欄の名前と段。鍵盤の下にそのまま続き、いっしょに動く
function buildGuitarKeys(shift) {
  buildKeyboard(shift, kSoundRows);
  const chordTop = $("keys").children[rowOf(59)];  // コードの欄(C2〜B3)の始まり
  chordTop.append(element("b", "", t("guitar.row.chord")));
  const keys = element("div", "hand-keys");
  keys.id = "hand-keys";
  keys.append(...kHandRows.map(([, name, group], i) =>
    element("div", `key part hand ${group}${kHandRows[i - 1]?.[2] !== group ? " head" : ""}`, t(`guitar.row.${name}`))));
  $("keys").append(keys);
  handLane();
}

function handLane() {
  let lane = $("hand-lane");
  if (lane) return lane;
  lane = element("div");
  lane.id = "hand-lane";
  for (const id of ["hand-rows", "hand-reach", "hand-lines", "hand-notes"]) {
    const layer = element("div");
    layer.id = id;
    lane.append(layer);
  }
  lane.firstChild.append(...kHandRows.map(([, , group], i) => element("div", `pitch-row ${group}${i % 2 ? " black" : ""}`)));
  for (const id of ["hand-before", "hand-after"]) {  // フォーカスの前後。上の欄と同じく、薄く見せて押すと移る
    const side = element("div", "aside-area");
    side.id = id;
    side.addEventListener("pointerdown", asidePress);
    lane.append(side);
  }
  $("rows").after(lane);
  return lane;
}

// 画面の上下の位置から段の番号を求める
function rowAt(clientY) {
  const grid = $("grid").getBoundingClientRect(), height = grid.height / rowCount();
  const lane = rollTrack()?.guitar ? $("hand-lane").getBoundingClientRect() : null;
  if (lane && clientY >= lane.top) return Math.min(rowCount() - 1, kMainRows + Math.floor((clientY - lane.top) / height));
  return Math.min((lane ? kMainRows : rowCount()) - 1, Math.max(0, Math.floor((clientY - grid.top) / height)));
}

// 音を、その高さの欄に置く
function placeInLane(node, pitch, row) {
  if (!node.classList.contains("note") || !rollTrack()?.guitar) return;
  const low = row >= kMainRows;
  if (low) node.style.setProperty("--row", row - kMainRows);
  const layer = node.parentNode;
  if (layer?.id === (low ? "notes" : "hand-notes")) $(low ? "hand-notes" : "notes").append(node);
}

// 再生に合わせて流している間は、下の欄の音も一緒に流す
function flowHand(view) {
  const strip = $("hand-flow");
  if (!view || !rollTrack()?.guitar) return strip?.remove();
  let box = strip;
  if (!box) {
    box = element("div");
    box.id = "hand-flow";
    handLane().append(box);
  }
  const width = view.seen / view.width;
  box.style.transform = `translateX(${((focus.from - view.at) / rollLength()) * 100}%)`;
  box.replaceChildren(...rollTrack().notes.filter((n) => rowOf(n[0]) >= kMainRows && n[1] < view.at + width * 2 && n[1] + n[2] > view.at - width).map(([pitch, start, length]) => {
    const node = element("div", "note");
    placeNote(node, [pitch, start - focus.from, length]);
    return node;
  }));
}

// 奏法指示(弦とストラム以外)は、区切りの線に置くひし形
function shapeGuitarNote(node, pitch) {
  const group = handGroup(pitch);
  node.dataset.group = group;
  node.classList.toggle("mark", !!group && group !== "string" && group !== "strum");
}

const markRow = (pitch) => !!handGroup(pitch) && !["string", "strum"].includes(handGroup(pitch));

// ひし形は線の上にあるので、右どなりのマスを押した時も、同じ指示をつかむ(重ねて置かない)
function markAt(event, box) {
  if (!rollTrack()?.guitar) return null;
  const pitch = pitchOf(rowAt(event.clientY));
  if (!markRow(pitch)) return null;
  const start = snap(((event.clientX - box.x) / box.width) * rollLength());
  return noteNodes().find((node) => node.classList.contains("mark") && node.value[0] === pitch && Math.abs(node.value[1] - start) < 1e-6) ?? null;
}

// ストラムは向きを矢印で出す。下の欄の音には高さの名前を書かない
function decorateGuitarNotes(track) {
  if (!track?.guitar) return;
  for (const node of noteNodes()) {
    const [pitch, start] = node.value ?? [];
    node.classList.toggle("strum", pitch === 35);
    if (pitch === 35) node.dataset.name = Math.round((focus.from + start) * 2) % 2 ? "↑" : "↓";
    else if (handGroup(pitch)) node.dataset.name = "";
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
  $("hand-reach").replaceChildren(...holds(track));
  $("hand-lines").replaceChildren(...[...$("grid-lines").querySelectorAll(".line:not(.leaving)")].map((line) => line.cloneNode()));
  const between = element("div", "gap");  // メロディとコードの間
  between.style.setProperty("--row", rowOf(59));
  const nodes = [between];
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
      const node = element("div", `hold ${group}`);
      node.style.left = `${percent(from)}%`;
      node.style.width = `${percent(to - from)}%`;
      node.style.setProperty("--row", rowOf(note[0]) - kMainRows);
      nodes.push(node);
    });
  }
  for (const [pitch, start, length] of track.notes) {
    const group = kHandRows.find((row) => row[0] === pitch)?.[2];
    if ((group !== "one" && group !== "bend") || length <= snapStep + 1e-6) continue;
    const from = Math.max(0, start - focus.from), to = Math.min(rollLength(), start + length - focus.from);
    if (to <= from) continue;
    const node = element("div", `span ${group}`);
    node.style.left = `${percent(from)}%`;
    node.style.width = `${percent(to - from)}%`;
    node.style.setProperty("--row", rowOf(pitch) - kMainRows);
    nodes.push(node);
  }
  const gap = element("div", "gap");  // 弦とストラムの間
  gap.style.setProperty("--row", rowOf(35) - kMainRows);
  nodes.push(gap);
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
  decorateGuitarNotes(track);
  drawReach(track);
  drawPositions(track);
}

// 開いた時は、コードの欄(C2〜B3)の上の端から見せる。すぐ下が弦
function guitarTop() {
  return (rowOf(59) - 1) * ($("grid").offsetHeight / rowCount());
}
$("chords").addEventListener("click", (event) => {
  const node = event.target.closest(".chord");
  if (!node || !rollTrack()?.guitar) return;
  const beat = focus.from + (parseFloat(node.style.left) / 100) * rollLength();
  openChord = openChord !== null && Math.abs(openChord - beat) < 1e-6 ? null : beat;
  drawPositions(rollTrack());
});

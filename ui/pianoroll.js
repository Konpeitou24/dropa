"use strict";

// ピアノロール。太い線が小節、中くらいの線が拍、細い線が16分。
//   空きを押して引く: 押した所からマウスの位置までのノートを置く(押すだけなら1マス)
//   ノートをドラッグ: 移動 / 右端をドラッグ: 長さ / Ctrl+クリック: 選択に足す / Ctrl+ドラッグ: 区切りに合わせず自由に / Delete: 消す
//   右ボタンの操作(メニューと範囲選択)は edit.js
const kLowPitch = 0, kHighPitch = 127, kStep = 0.25;
const kFine = 1 / 32;  // 区切りに合わせない時の、いちばん短い長さ(拍)  // MIDI の全音域(C-1〜G9)
let notes = [];     // 表示中の範囲で始まるノート [pitch, start(範囲の先頭から), length]
let selection = new Set();  // 選んだノート(edit.js の keyOf)
let drawnKey = "";  // 今描いたばかりの音。これだけが選ばれている時は、続けて描ける
let shown = "";     // 今表示している範囲(変わった時だけ選択を外す)
let drawnShifts = "";
let holding = false;  // ノートを引いている間。ノートの一覧は差し替えない

let closing = null;  // 閉じる動きの途中
const rollOpen = () => !$("roll").hidden && !closing;
const rollTrack = () => project?.tracks.find((t) => t.id === focus?.track);
const rollLength = () => focus.to - focus.from;
// 段の並び。仮音源は鍵盤(上が高い)、ドラムは名前の付いたパッド(drums.js)
let drumRoll = false;
let unplayed = [];  // ドラムの段に無い高さのノート。見せないが、消さずに送り返す
let builtPads = "";
let ownRows = null;  // ギターの段の並び(guitarroll.js)
const rowCount = () => (drumRoll ? pads.length : ownRows ? ownRows.length : kHighPitch - kLowPitch + 1);
const rowOf = (pitch) => (drumRoll ? pads.findIndex((pad) => pad.pitch === pitch) : ownRows ? ownRows.indexOf(chordRowKey(pitch)) : kHighPitch - pitch);
const pitchOf = (row) => (drumRoll ? pads[row].pitch : ownRows ? ownRows[row] : kHighPitch - row);
const isBlackKey = (pitch) => [1, 3, 6, 8, 10].includes(pitch % 12);
const snap = (beat) => Math.floor(beat / snapStep + 1e-6) * snapStep;

// 下から出てくる。高さを動かすので、上の一覧も一緒に滑らかに縮む
const rollFrames = () => [{ height: "0px", opacity: 0, marginTop: "0px" },
  { height: `${$("roll").offsetHeight}px`, opacity: 1, marginTop: getComputedStyle($("roll")).marginTop }];

function openRoll() {
  const wasClosed = !rollOpen();
  const key = `${focus.track}:${focus.from}`;
  const moved = key !== shown;
  if (moved) selection.clear();
  const [oldTrack, oldFrom] = shown.split(":").map(Number);
  const sameTrack = oldTrack === focus.track, side = Math.sign(focus.from - oldFrom);
  shown = key;
  closing?.cancel();
  closing = null;
  const panel = $("roll");
  panel.hidden = false;
  // 同じ幅で横へ移る時は、移る前の盤を写しておき、並べて流す
  const pan = moved && !wasClosed && side && Number($("grid").style.getPropertyValue("--beats")) === rollLength()
    ? copyView() : null;
  if (moved) $("roll-scroll").scrollLeft = 0;
  if (moved) clearNotes();  // 別の範囲の音からは、滑らせずに入れ替える
  const wasDrum = drumRoll;
  renderRoll();
  // 移った向きから入ってくる(右へ移れば右から)。トラックだけ替えた時は、その場で切り替える
  if (pan) panView(pan, side, Math.abs(focus.from - oldFrom));
  else if (moved && !wasClosed) animate($("notes"), [{ opacity: 0 }, { opacity: 1 }], 220);

  const scroller = $("roll-scroll");
  // 同じトラックを横へ移るだけなら高さは変えない。トラックを替えた時は、その音の高さへ滑る
  if (wasClosed || wasDrum !== drumRoll || (!sameTrack && notes.length)) {
    const middle = notes.length ? notes.reduce((sum, n) => sum + rowOf(n[0]), 0) / notes.length
      : drumRoll ? rowCount() - 1 : rowOf(ownRows ? 67 : 60);
    const top = chordRowsOn() ? guitarScroll(scroller) : ((middle + 0.5) / rowCount()) * scroller.scrollHeight - scroller.clientHeight / 2;
    scroller.scrollTo({ top, behavior: wasClosed || calm.matches ? "instant" : "smooth" });
  }
  if (wasClosed) animate(panel, rollFrames(), 240);
}

function closeRoll(immediately = false) {
  selection.clear();
  closeMenu();
  shown = "";
  window.endFollow?.();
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
  // 引いている途中に状態が届く(自動保存の通知など)と、添字がずれてしまうので、離すまで待つ
  if (!rollOpen() || holding) return;
  const track = rollTrack();
  if (!track || track.automation) return closeRoll();
  $("roll").classList.toggle("tuning", !!track.audio);
  if (track.audio) { window.endFollow?.(); return renderTune(track); }  // 録った音は、音程を直す欄を出す
  const length = rollLength();
  buildRows(track);
  const shifts = JSON.stringify(shiftList());
  if (shifts !== drawnShifts) { drawnShifts = shifts; selection.clear(); }  // 高さが変わると、選んだ音を指せなくなる
  const inRange = toRows(rollNotes(track).filter((n) => n[1] >= focus.from && n[1] < focus.to))
    .map(([p, s, l, c, v, x, was]) => [p, s - focus.from, l, c ?? 0, velOf(v), ...(x || was ? [x ?? 0] : []), ...(was ? [was] : [])]);
  notes = inRange.filter((n) => rowOf(n[0]) >= 0);
  unplayed = inRange.filter((n) => rowOf(n[0]) < 0);
  const firstBar = focus.from / 4 + 1, lastBar = focus.to / 4;
  // 名前を主役に、小節は再生位置と同じ書き方(小さな見出し+数字)で添える
  const bars = element("span", "roll-bars");
  bars.append(element("small", "", t("roll.bar")), element("b", "", firstBar === lastBar ? `${firstBar}` : `${firstBar}–${lastBar}`));
  $("roll-name").replaceChildren(element("span", "roll-track", trackName(track)), bars);
  showSwing(track);
  $("roll").dataset.color = (track.id - 1) % 6;  // ノートはトラックの色にする
  const grid = $("grid");
  const was = Number(grid.style.getPropertyValue("--beats")), wasWidth = grid.offsetWidth;
  grid.style.setProperty("--beats", length);
  applyZoom();
  // 表示の上限を超えた伸び縮みは1拍の幅が変わらない。割合で滑らせると一度広がって戻って見えるので、動かさない
  const still = was && was !== length && Math.abs(wasWidth / was - grid.offsetWidth / length) < 0.5;
  grid.classList.toggle("still", !!still);
  grid.classList.toggle("long", length / shownZoom() > 32);  // 一度に多く見える時は16分の線を省く

  // 線は使い回して、範囲の長さが変わる時は滑って詰まる
  const box = $("grid-lines");
  const count = length / gridStep + 1;  // 両端も小節の太線
  const kept = box.querySelectorAll(".line:not(.leaving)");
  for (let step = 0; step < count; step++) {
    const beat = step * gridStep;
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
  for (let step = count; step < kept.length; step++) {
    if (still) kept[step].remove();
    else leave(kept[step], [{ opacity: 1 }, { opacity: 0 }]);
  }
  renderRollRuler();
  renderKeyZones(track);
  renderPeek();
  renderNotes();
  placeAround();
  window.refreshFollow?.();
  moveRollHead(transport.beat);
  if (still) {
    void grid.offsetWidth;  // 置き直した位置を確定させてから、動きを戻す
    grid.classList.remove("still");
  }
  const scroller = $("roll-scroll");
  if (was && length > was && scroller.scrollWidth - scroller.clientWidth > 1) flashScrollbar(scroller);
}

// 続きが横にあることを、スクロールバーを一瞬白くして知らせる
let flashTimer = 0;
function flashScrollbar(scroller) {
  clearTimeout(flashTimer);
  scroller.classList.add("flash");
  flashTimer = setTimeout(() => scroller.classList.remove("flash"), 500);
}

// ピアノロールの目盛り。表示中の小節に番号と拍の線を並べる
// SWING はドラムだけ。掛かっている間は色が付くので、画面を閉じていても気付ける
function showSwing(track) {
  const input = $("swing"), percent = Math.round((track.swing ?? 0) * 100);
  $("swing-cell").hidden = !track.drum;
  $("swing-cell").classList.toggle("on", percent > 0);
  if (document.activeElement !== input) input.value = percent;
}
$("swing").addEventListener("change", () => {
  const track = rollTrack();
  if (track) send({ type: "setSwing", id: track.id, value: Math.max(0, Math.min(100, Number($("swing").value) || 0)) / 100 });
});

function renderRollRuler() {
  $("roll-ruler").replaceChildren(...Array.from({ length: rollLength() / 4 }, (_, i) => {
    const node = element("div", "bar");
    node.append(element("b", "", String(focus.from / 4 + i + 1)), ...Array.from({ length: 4 }, () => element("i")));
    return node;
  }));
}

// ドラムは叩いた瞬間を1マスで見せる。手で止める印がある時だけ、長さを見せる
function placeNote(node, [pitch, start, length, mark, velocity], shift = 0) {
  if (velocity !== undefined) node.style.setProperty("--vel", velocity / 127);
  const shown = drumRoll && !mark ? kStep : length;
  node.style.left = `${(start / rollLength()) * 100}%`;
  // となりの音とは、見た目だけ 2px 空ける(鳴る長さは変えない)
  node.style.width = `calc(${(Math.min(shown, rollLength() - start) / rollLength()) * 100}% - 2px)`;
  node.style.setProperty("--row", rowOf(pitch) + shift);
  shapeGuitarNote(node, pitch);
  if (drumRoll) {  // 余韻の帯。幅は1マスの何倍かで持つ
    const steps = mark ? 0 : Math.min(ringBeats(pitch, start), rollLength() - start) / kStep - 1;
    node.style.setProperty("--tail", Math.max(0, steps));
  }
}

// シンバルが鳴り続ける拍数。ハット開は、次にハットを閉じる所まで
function ringBeats(pitch, start) {
  const seconds = rollTrack()?.ring?.[pitch];
  if (!seconds) return 0;
  const beats = (seconds * project.bpm) / 60;
  if (pitch !== 46) return beats;
  return Math.min(beats, ...notes.filter((n) => (n[0] === 42 || n[0] === 44) && n[1] > start).map((n) => n[1] - start));
}

const noteNodes = () => [...document.querySelectorAll("#notes .note:not(.leaving):not(.carried)")];
const rowAt = (clientY) => {
  const grid = $("grid").getBoundingClientRect(), height = grid.height / rowCount();
  let y = clientY - grid.top;
  const pin = chordRowsOn() ? pinOffset() : 0;  // 下に貼り付いた奏法の段は、ずれた分を戻して読む
  if (pin && y >= ownRows.filter(inChordArea).length * height + pin) y -= pin;
  return Math.min(rowCount() - 1, Math.max(0, Math.floor(y / height)));
};
const noteNode = (index) => noteNodes().find((node) => node.dataset.index === String(index));
const clearNotes = () => $("notes").replaceChildren();
const popIn = (node) => animate(node, [{ opacity: 0, transform: "scale(0.6, 0.4)" }, { opacity: 1, transform: "none" }], 180);
const popOut = (node) => {
  delete node.dataset.index;
  leave(node, [{ opacity: 1, transform: "none" }, { opacity: 0, transform: "scale(0.7, 0.2)" }]);
};

// ノートに出す音名
const noteLabel = ([pitch, at]) => drumRoll ? "" : `${noteNames(mod12(shiftAt(focus.from + at)))[pitch % 12]}${Math.floor(pitch / 12) - 1}`;

function renderNotes() {
  queueMicrotask(() => window.renderVelLane?.());  // 下の欄は、描き終えてから合わせる
  const layer = $("notes");
  // 範囲より前から続いている音は、薄く出して知らせる(編集はその小節をフォーカスする)
  for (const node of document.querySelectorAll("#notes .carried")) node.remove();
  const carried = (n) => n[1] < focus.from && n[1] + n[2] > focus.from && rowOf(n[0]) >= 0 && (!drumRoll || n[3] === 1);
  for (const [p, s, l, c] of toRows(rollNotes(rollTrack())).filter(carried)) {
    const node = element("div", "note carried");
    placeNote(node, [p, 0, s + l - focus.from, c]);
    layer.append(node);
  }
  const { pairs, rest } = pairNodes(noteNodes(), notes);
  const excluded = drumRoll || ownRows ? new Set() : excludedNotes(notes.map(([p, s, l, c]) => [p, focus.from + s, l, c]));
  notes.forEach((value, i) => {
    let node = pairs[i];
    if (!node) {
      node = element("div", "note");
      const tail = element("i", "tail");
      tail.append(element("i", "grip"));
      node.append(tail, element("i", "grip start"), element("i", "grip"));
      layer.append(node);
      jump(node, () => placeNote(node, value));
      popIn(node);
    } else {
      placeNote(node, value);
    }
    node.value = [...value];
    node.dataset.name = noteLabel(value);
    node.classList.toggle("hit", drumRoll);
    node.classList.toggle("cymbal", drumRoll && !!drumPad(value[0])?.cymbal);
    node.classList.toggle("stopped", drumRoll && value[3] === 1);
    node.dataset.index = i;
    node.classList.toggle("selected", selection.has(keyOf(value)));
    node.classList.toggle("off-chord", excluded.has(i));
    drawBend(node, rollTrack()?.guitar && bendable(value[0]) ? value[5] : 0);
  });
  for (const node of rest) popOut(node);
  renderChords();
  drawGuitar();
}

function sendNotes() {
  const track = rollTrack();
  if (track.guitar) settleGuitar();
  const list = fromRows([...notes, ...unplayed]).map(([p, s, ...rest]) => [p - viewShift(track, focus.from + s), focus.from + s, ...rest]);
  // ギターは、段や和音名が打ち込みから決まるので、返事を待たずに手元も合わせる
  if (track.guitar) track.notes = [...track.notes.filter((n) => n[1] < focus.from || n[1] >= focus.to), ...list];
  send({ type: "setNotes", track: focus.track, from: focus.from, to: focus.to, notes: list });
}

function onGridPointer(event) {
  if (!rollOpen()) return;
  if (event.button === 2) return rightPress(event);
  if (event.button !== 0) return;
  event.preventDefault();
  if (velocityHeld) return velocityPress(event);
  const length = rollLength();
  const grid = $("grid"), box = grid.getBoundingClientRect();
  const rowHeight = box.height / rowCount();
  const beatWidth = box.width / length;
  let node = event.target.closest(".note:not(.carried)") ?? markAt(event, box);

  let resizing = event.target.classList.contains("grip");
  const fromStart = resizing && event.target.classList.contains("start");  // 左端: 終わりは動かさない
  const adding = event.ctrlKey || event.shiftKey;  // 押している間は、選んだ音を外さない
  if (!node && adding) return;
  const created = !node;
  // 選んである時に何も無い所を押して離したら、選ぶのをやめるだけ(引いた時は描く)
  const clearing = created && selection.size > 0 && !(selection.size === 1 && selection.has(drawnKey));
  let index, toggled = null;  // toggled: Ctrl で押した時の、押す前の選択
  if (created) {
    const start = Math.max(0, snap((event.clientX - box.x) / beatWidth));
    const pitch = pitchOf(rowAt(event.clientY));
    if (isChordRow(pitch)) return;  // 畳んだコードの段には置かない
    const size = drumRoll ? kStep : handGroup(pitch) === "bend" ? Math.min(1, length - start) : snapStep;  // 曲げと揺れは、1拍分で置いて引いて伸ばす
    index = notes.push([pitch, start, size, 0, kDefaultVelocity]) - 1;
    selection = new Set([keyOf(notes[index])]);
    resizing = !drumRoll && !markRow(pitch);  // ドラムと奏法指示は、引くと置く場所が動く
  } else {
    index = Number(node.dataset.index);
    const key = keyOf(notes[index]);
    if (adding && !event.ctrlKey) {  // Shift: 選択に足す・外す
      if (!selection.delete(key)) selection.add(key);
      return renderNotes();
    }
    if (event.ctrlKey) toggled = new Set(selection);  // 動かさずに離した時だけ、足す・外す
    if (!selection.has(key)) selection = new Set([key]);
  }
  renderNotes();
  node = noteNode(index);
  if (!node) return;

  // 選んだ音はまとめて動く。移動はマスと段の区切りでカクッと進む。長さは指についてきて、置かれる形を影で示す
  // ドラムで長さを変えられるのは、手で止められるシンバルだけ
  const group = notes.map((_, i) => i).filter((i) => selection.has(keyOf(notes[i]))
    && (!drumRoll || !resizing || drumPad(notes[i][0]).cymbal));
  const nodes = group.map(noteNode);
  const origin = group.map((i) => [...notes[i]]);
  const [pitch, start, noteWidth] = notes[index];
  const ghosts = group.map(() => element("div", "note ghost"));
  const within = (value, low, high) => Math.min(high, Math.max(low, value));
  const bound = (pick, low, high) => (delta) => within(delta, low - Math.min(...origin.map(pick)), high - Math.max(...origin.map(pick)));
  // コードの段と、その下の段は行き来しない
  const chordCount = ownRows?.filter(inChordArea).length ?? 0;
  const same = origin.filter((n) => inChordArea(n[0]) === inChordArea(pitch));
  const top = inChordArea(pitch) ? 0 : chordCount, bottom = (inChordArea(pitch) ? chordCount : rowCount()) - 1;
  const rows = (delta) => within(delta, top - Math.min(...same.map((n) => rowOf(n[0]))), bottom - Math.max(...same.map((n) => rowOf(n[0])))), beatsWithin = bound((n) => n[1], 0, length - kStep);
  let changed = created;
  preview(pitch, notes[index][4]);
  let heard = pitch;
  const cutting = drumRoll && resizing;  // シンバルを止める位置を決めている
  let sideways = false;  // 横に動かすまでは、長さを変えない
  holding = true;
  drag(grid, event, (dx, dy, at) => {
    const free = at.ctrlKey;  // Ctrl を押している間は、区切りに合わせない
    const stepped = (beats) => (free ? beats : Math.round(beats / snapStep) * snapStep);
    const least = free ? kFine : snapStep;
    sideways ||= Math.abs(dx) > 3;
    if ((cutting || (created && handGroup(pitch) === "bend")) && !sideways) return;
    if (!ghosts[0].isConnected) {
      $("notes").prepend(...ghosts);
      group.forEach((i, k) => { jump(ghosts[k], () => placeNote(ghosts[k], notes[i])); nodes[k].classList.add("dragging"); });
    }
    let delta, down, along;
    if (fromStart) {
      // 左端は、マウスに近い方の区切り(右へ行き過ぎても1マスは残る)
      const head = (event.clientX + dx - grid.getBoundingClientRect().x) / beatWidth;
      delta = within(stepped(head) - start, -start, noteWidth - least);
      along = head - start;
    } else if (resizing) {
      // 右端はマウスの位置。影は、マウスに近い方の区切りまで(左へ行き過ぎても1マスは残る)
      const end = (event.clientX + dx - grid.getBoundingClientRect().x) / beatWidth;
      delta = within(stepped(end) - start, least, length - start) - noteWidth;
      along = end - start - noteWidth;
    } else {
      down = rows(Math.round(dy / rowHeight));
      delta = beatsWithin(stepped(dx / beatWidth));
    }
    group.forEach((i, k) => {
      const [p, s, l] = origin[k];
      if (fromStart) {
        const end = s + l;
        notes[i][1] = within(s + delta, 0, end - Math.min(least, l));
        notes[i][2] = end - notes[i][1];
        const shown = within(s + along, 0, end - Math.min(least, l));
        placeNote(nodes[k], [p, shown, end - shown]);
      } else if (resizing) {
        notes[i][2] = within(l + delta, Math.min(least, l), length - s);
        let shown = within(l + along, Math.min(least, l), length - s);
        if (cutting) {  // 鳴り切る所まで引いたら、止める印を外す
          const full = notes[i][2] >= Math.min(ringBeats(p, s), length - s) - kStep / 2;
          notes[i][3] = full ? 0 : 1;
          if (full) notes[i][2] = kStep;
          nodes[k].classList.toggle("stopped", !full);
          if (full) shown = kStep;
        }
        placeNote(nodes[k], [p, s, shown, notes[i][3]]);
      } else {
        const shift = inChordArea(p) === inChordArea(pitch) ? down : 0;
        notes[i][0] = shift ? pitchOf(rowOf(p) + shift) : p;
        notes[i][1] = s + delta;
        placeNote(nodes[k], [p, s + delta, l, notes[i][3]], shift);
        nodes[k].dataset.name = noteLabel(notes[i]);  // 動かしている間も、今の高さの音名にする
      }
      placeNote(ghosts[k], notes[i]);
    });
    selection = new Set(group.map((i) => keyOf(notes[i])));
    if (notes[index][0] !== heard) preview(heard = notes[index][0], notes[index][4]);  // 高さが変わるたびに鳴らす
    changed = true;
  }, (moved) => {
    holding = false;
    ghosts.forEach((ghost) => ghost.remove());
    group.forEach((i, k) => {
      nodes[k].classList.remove("dragging");
      placeNote(nodes[k], notes[i]);
      nodes[k].value = [...notes[i]];
    });
    if (!moved && clearing) {
      notes.splice(index, 1);
      selection.clear();
      renderRoll();
      return;
    }
    if (created) drawnKey = keyOf(notes[index]);
    if (!moved && toggled) {
      const key = keyOf(notes[index]);
      if (!toggled.delete(key)) toggled.add(key);
      selection = toggled;
      renderNotes();
    } else if (!moved && !created) {  // 動かさずに離したら、その音だけを選ぶ
      selection = new Set([keyOf(notes[index])]);
      renderNotes();
    }
    if (changed) { sendNotes(); if (rollTrack().guitar) renderRoll(); else renderChords(); }
    else renderRoll();  // 引いている間に届いた分を反映する
  });
}

// ピアノロール内の再生バー
function moveRollHead(songBeat) {
  if (!rollOpen() || !focus) return;
  if (window.tuning?.()) return tunePlayhead(songBeat);
  const at = songBeat === undefined ? -1 : (songBeat - focus.from) / rollLength();
  $("roll-head").hidden = !(at >= 0 && at < 1);
  $("roll-head").style.left = `${at * 100}%`;
  // 鳴っている音と鍵盤を光らせる。曲を流している間は、流している層の音を見る
  const strip = window.followPlayback?.(songBeat);
  const local = !transport.playing ? -1 : strip ? songBeat : songBeat - focus.from;
  const sounding = new Set();
  for (const node of strip ? strip.querySelectorAll(".note:not(.ghost)") : noteNodes()) {
    const value = node.value;
    const on = !!value && local >= value[1] && local < value[1] + value[2];
    node.classList.toggle("sounding", on);
    if (on) sounding.add(rowOf(value[0]));
  }
  keyList().forEach((key, row) => key.classList.toggle("sounding", sounding.has(row)));
}

// フォーカスの終わりを1小節ずつ動かす
function resizeFocus(delta) {
  const to = focus.to + delta * 4;
  if (to <= focus.from) return;
  setFocus(focus.track, focus.from, to);
  openRoll();
}

// 段の種類が変わった時だけ作り直す(ドラムは読み込んだ音が変わった時も)
function buildRows(track) {
  const drum = !!track.drum;
  const shift = viewShift(track, focus.from);  // 鍵盤は、範囲の先頭のキーに合わせる
  const own = track.guitar ? guitarRows() : null;
  const signature = drum ? JSON.stringify([track.id, track.pads, track.padNames, shownPads(track).map((pad) => pad.pitch)])
    : own ? `guitar:${own}:${keyShift()}` : `keys:${shift}`;
  $("roll").classList.toggle("drum", drum);
  const bar = $("sound-bar");  // 言葉と音源の一覧が読み込まれてから作る
  if (!bar.firstChild) bar.append(soundSwitch(track.id, false));
  showSound(bar.firstChild, track);
  if (signature === builtPads) return;
  builtPads = signature;
  if (drum !== drumRoll || String(own) !== String(ownRows)) clearNotes();
  drumRoll = drum;
  ownRows = own;
  if (drum) pads = shownPads(track);
  $("roll").style.setProperty("--drum-rows", pads.length);
  if (drum) {
    buildPads(track);
    $("rows").replaceChildren(...pads.map((pad, i) => element("div", `pitch-row${i % 2 ? " black" : ""}`)));
  } else if (own) {
    buildGuitarKeys(shift);
  } else {
    buildKeyboard(shift);
  }
}

// 段の種類。shift だけ移調したキーで、黒鍵の形と主音の位置を決める
const rowKind = (pitch, shift) => {
  const step = mod12(pitch - shift);
  return `${isBlackKey(step) ? " black" : ""}${step === 0 ? " c tonic" : ""}${step === 5 ? " f" : ""}`;
};

// 移調した区間の、段の縞模様
function zoneStripes(shift) {
  const stops = Array.from({ length: 12 }, (_, row) => {
    const step = mod12(kHighPitch - row - shift);
    const color = step === 0 ? "var(--zone-tonic)" : isBlackKey(step) ? "var(--bg)" : "var(--zone-white)";
    return `${color} calc(${row} * var(--row-h)) calc(${row + 1} * var(--row-h))`;
  });
  return `repeating-linear-gradient(180deg, ${stops.join(", ")})`;
}

// 範囲の途中で移調する所は、その区間の段を塗り直す
function renderKeyZones(track) {
  const base = shiftAt(focus.from);
  const changes = track.drum ? [] : shiftList().filter(([at]) => at > focus.from && at < focus.to);
  $("key-zones").replaceChildren(...changes.flatMap(([at, shift], i) => {
    if (shift === base) return [];
    const node = element("div", "key-zone");
    node.style.left = `${((at - focus.from) / rollLength()) * 100}%`;
    node.style.width = `${(((changes[i + 1]?.[0] ?? focus.to) - at) / rollLength()) * 100}%`;
    node.style.background = zoneStripes(shift);
    return node;
  }));
}

function buildKeyboard(shift = 0, pitches = null) {
  const keys = [], rows = [];
  for (const pitch of pitches ?? Array.from({ length: kHighPitch - kLowPitch + 1 }, (_, i) => kHighPitch - i)) {
    const kind = rowKind(pitch, shift);
    const name = mod12(pitch - shift) === 0 ? `${kTonicNames[pitch % 12]}${Math.floor(pitch / 12) - 1}` : "";
    keys.push(element("div", `key${kind}`, name));
    rows.push(element("div", `pitch-row${kind}`));
  }
  $("keys").replaceChildren(...keys);
  $("rows").replaceChildren(...rows);
}

// 盤の操作を一度だけつなぐ
function buildRoll() {
  buildKeyboard();
  builtPads = "keys:0";
  buildDrums();
  $("grid").addEventListener("pointerdown", onGridPointer);
  seekOnPress($("roll-ruler"), (x) => {
    const box = $("roll-ruler").getBoundingClientRect();
    return focus.from + Math.min(rollLength(), Math.max(0, ((x - box.x) / box.width) * rollLength()));
  });
  $("grid").addEventListener("contextmenu", (event) => event.preventDefault());
  $("roll-close").addEventListener("click", () => runCommand("roll.close"));
  $("roll-shorter").addEventListener("click", () => resizeFocus(-1));
  $("roll-longer").addEventListener("click", () => resizeFocus(1));
}
buildRoll();

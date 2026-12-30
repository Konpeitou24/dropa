"use strict";

// ---- 録った音の音程を直す欄。ピアノロールと同じ場所に、フォーカスした範囲を出す ----
// 声は音ごとの塊と音程の線。高さはマス目に丸めず、そのまま出す
const takes = new Map();  // "トラック:番号" → 解析の結果
const asked = new Set();
const chosen = new Set();  // 選んだ塊 "トラック:番号:塊"
let tuneView = null;       // 描いた塊の場所と、縦の範囲
let tuneDrag = null;
// 見ている場所と大きさ。フォーカスが変わると、その範囲へ戻る
let tuneFrom = 0, tuneLift = 0, tuneHome = "", tuneHead, tuneFollowed = false, tuneSeeking = false;
let tuneZoomX = load("tuneZoomX", 1), tuneZoomY = load("tuneZoomY", 1);
const kTuneBeats = 16, kTuneRange = 24, kTuneRow = 20;  // 初めは4小節と2オクターブ。段は高くしすぎない
const tuneSpan = () => Math.max(focus.to - focus.from, kTuneBeats) / tuneZoomX;
const homeFrom = () => Math.max(0, Math.min(focus.from, Math.floor((focus.from + focus.to - tuneSpan()) / 8) * 4));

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

// C++ の shapeOf と同じ: 塊の中の中心からのずれ。smooth で、細かい震えと出入りの跳ねを取る
function shapeOf(take, note) {
  const raw = take.pitch.slice(note.from, note.to).map((p) => (p > 0 && Math.abs(p - note.center) < 3 ? p - note.center : 0));
  if (!note.smooth) return raw;
  return raw.map((v, i) => {
    const near = raw.slice(Math.max(0, i - 3), i + 4);
    const inside = Math.min(1, Math.min(i, raw.length - 1 - i) / 15);
    return v + ((near.reduce((a, b) => a + b, 0) / near.length) * inside - v) * note.smooth;
  });
}

const clipsOf = (track) => (track.clips ?? []).map(([start, beats, sample], index) => ({ start, beats, sample, index, key: `${track.id}:${index}` }));
// 見えている範囲に掛かっている録音
const clipsInView = (track) => clipsOf(track).filter((c) => c.start < tuneFrom + tuneSpan() && c.start + c.beats > tuneFrom);

function renderTune(track) {
  const bars = element("span", "roll-bars");
  const first = focus.from / 4 + 1, last = focus.to / 4;
  bars.append(element("small", "", t("roll.bar")), element("b", "", first === last ? `${first}` : `${first}–${last}`));
  $("roll-name").replaceChildren(element("span", "roll-track", trackName(track)), bars);
  $("roll").dataset.color = (track.id - 1) % 6;
  const home = `${track.id}:${focus.from}:${focus.to}`;
  if (home !== tuneHome) {
    tuneHome = home;
    tuneFrom = homeFrom();
    tuneLift = 0;
  }
  // 開いた直後は、再生の知らせがまだ来ないので、今の位置を線にする
  if (!transport.playing) tuneHead = transport.beat;
  askPitch(track);
  drawTune();
}

function askPitch(track) {
  for (const clip of clipsInView(track)) {
    if (takes.get(clip.key)?.sample === clip.sample || asked.has(`${clip.key}:${clip.sample}`)) continue;
    asked.add(`${clip.key}:${clip.sample}`);
    send({ type: "pitch", id: track.id, index: clip.index });
  }
}

function receivePitch(data) {
  takes.set(`${data.id}:${data.index}`, data);
  asked.delete(`${data.id}:${data.index}:${data.sample}`);
  if (tuning()) drawTune();
}

function tuning() { return rollOpen() && !!rollTrack()?.audio; }

// 今見えている塊
function shownNotes() {
  const track = rollTrack(), out = [];
  for (const clip of clipsInView(track)) {
    const take = takes.get(clip.key);
    if (!take) continue;
    const beatOf = (frame) => clip.start + (frame * take.hop * project.bpm) / 60;
    take.notes.forEach((note, i) => {
      if (beatOf(note.to) > tuneFrom && beatOf(note.from) < tuneFrom + tuneSpan()) out.push({ clip, take, note, id: `${clip.key}:${i}`, beatOf });
    });
  }
  return out;
}

// つまみと操作の相手: 選んだ塊。選んでいなければ、フォーカスの中の全部
function targets() {
  const all = shownNotes(), picked = all.filter((s) => chosen.has(s.id));
  return picked.length ? picked : all.filter((s) => s.beatOf(s.note.to) > focus.from && s.beatOf(s.note.from) < focus.to);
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
  // 縦は歌っている高さを真ん中に。このトラック全体で決めるので、横へ動かしても跳ねない
  const centers = clipsOf(rollTrack()).flatMap((c) => takes.get(c.key)?.notes.map((n) => n.center) ?? []);
  const bottom = centers.length ? Math.floor(Math.min(...centers)) : 57, top = centers.length ? Math.ceil(Math.max(...centers)) : 64;
  const count = Math.max(8, Math.round(Math.max(kTuneRange, top - bottom + 6, height / kTuneRow) / tuneZoomY));
  const low = Math.round((bottom + top - count) / 2) + tuneLift, high = low + count;
  const row = height / count;
  const y = (pitch) => (high - pitch - 0.5) * row;
  const span = tuneSpan();
  const x = (beat) => ((beat - tuneFrom) / span) * width;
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
  for (let beat = Math.ceil(tuneFrom); beat <= tuneFrom + span; beat++) {
    pen.fillStyle = text;
    pen.globalAlpha = beat % 4 === 0 ? 0.3 : 0.1;
    pen.fillRect(Math.round(x(beat)), 0, 1, height);
    if (beat % 4 === 0) {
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
        pen[down ? "lineTo" : "moveTo"](x(beatOf(f + 0.5)), y(pitchAt(p, f - note.from)));
        down = true;
      }
      pen.globalAlpha = alpha;
      pen.lineWidth = width_;
      pen.strokeStyle = text;
      pen.stroke();
    };
    const changed = note.shift || note.correct || note.flat || note.smooth, shape = shapeOf(take, note);
    if (changed) line((p) => p, 0.28, 1);
    line((p, i) => center + shape[i] * (1 - note.flat), 0.95, 1.6);
  }
  // フォーカスの外は薄く。再生中は、再生の線
  pen.fillStyle = style.backgroundColor;
  pen.globalAlpha = 0.5;
  pen.fillRect(0, 0, Math.max(0, x(focus.from)), height);
  pen.fillRect(x(focus.to), 0, Math.max(0, width - x(focus.to)), height);
  pen.globalAlpha = 1;
  if (tuneHead !== undefined) {
    pen.fillStyle = text;
    pen.fillRect(x(tuneHead), 0, 2, height);
  }
  if (tuneDrag?.band) {
    const [a, b] = tuneDrag.band;
    pen.fillStyle = color;
    pen.globalAlpha = 0.18;
    pen.fillRect(Math.min(a, b), 0, Math.abs(b - a), height);
    pen.globalAlpha = 1;
  }
  tuneView = { low, high, row, boxes, width };
  showTuneKnobs();
}

function showTuneKnobs() {
  const first = targets()[0]?.note;
  for (const name of ["correct", "flat", "smooth"]) {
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
    const tunes = take.notes.map((n, note) => ({ note, shift: n.shift, correct: n.correct, flat: n.flat, smooth: n.smooth ?? 0 }))
      .filter((n) => n.shift || n.correct || n.flat || n.smooth);
    send({ type: "setTune", id: track.id, index: clip.index, tunes });
  }
}

const noteAt = (px, py) => tuneView?.boxes.find((b) => px >= b.x && px <= b.x + b.width && py >= b.y - 3 && py <= b.y + b.height + 3);

function panTune(beats, rows = 0) {
  tuneFrom = Math.max(0, beats);
  tuneLift = Math.max(-36, Math.min(36, rows));
  askPitch(rollTrack());
  drawTune();
}

// 再生位置の線は、止まっていても出す。再生中に画面の端まで来たら曲の方を送り、止めたら元の場所へ戻る
// 追いかけるのは線が動いた時だけ。自分で別の場所へ送った画面は、引き戻さない
function tunePlayhead(beat) {
  const last = tuneHead, span = tuneSpan();
  tuneHead = beat;
  if (!transport.playing && tuneFollowed) {
    tuneFollowed = false;
    const home = homeFrom();  // 線が見えなくなる時は、戻らずにその場に残る
    return beat >= home && beat <= home + span ? panTune(home, tuneLift) : drawTune();
  }
  if (last !== undefined && beat !== last && !tuneDrag && !tuneSeeking) {
    const seen = last >= tuneFrom && last <= tuneFrom + span, jumped = Math.abs(beat - last) > 2;  // 描画が遅れた分は、飛んだと数えない
    const out = beat < tuneFrom || beat > tuneFrom + span * (transport.playing ? 0.9 : 1);
    if (out && (!transport.playing || seen || jumped)) {
      tuneFollowed ||= transport.playing;
      return panTune(beat - span * 0.1, tuneLift);
    }
  }
  drawTune();
}

// ホイール: 鍵盤の欄と同じ割り当てで、横送りと拡大。そのまま回すと上下
function wheelTune(event) {
  const delta = event.deltaY || event.deltaX;
  if (!tuning() || !delta) return;
  event.preventDefault();
  event.stopPropagation();
  const action = wheelAction(wheelChord(event)), width = $("tune-view").clientWidth;
  const factor = delta < 0 ? 1.15 : 1 / 1.15;
  if (action === "wheel.zoomX") {
    const at = (event.clientX - $("tune-view").getBoundingClientRect().left) / width, beat = tuneFrom + at * tuneSpan();
    store("tuneZoomX", tuneZoomX = Math.max(0.25, Math.min(8, tuneZoomX * factor)));
    return panTune(beat - at * tuneSpan(), tuneLift);
  }
  if (action === "wheel.zoomY") {
    store("tuneZoomY", tuneZoomY = Math.max(0.5, Math.min(3, tuneZoomY * factor)));
    return drawTune();
  }
  const sideways = action === "wheel.scrollX" || Math.abs(event.deltaX) > Math.abs(event.deltaY);
  if (sideways) panTune(tuneFrom + (delta / width) * tuneSpan(), tuneLift);
  else panTune(tuneFrom, tuneLift - Math.sign(delta) * 2);
}

function pressTune(event) {
  if (event.button === 1 && tuneView) {  // 中ボタンで掴んで動かす
    $("tune-view").setPointerCapture(event.pointerId);
    tuneDrag = { pan: { x: event.clientX, y: event.clientY, from: tuneFrom, lift: tuneLift } };
    return;
  }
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
  if (tuneDrag.pan) {
    const start = tuneDrag.pan;
    return panTune(start.from - ((event.clientX - start.x) / tuneView.width) * tuneSpan(), start.lift + Math.round((event.clientY - start.y) / tuneView.row));
  }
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

for (const name of ["correct", "flat", "smooth"]) {
  const input = $(`tune-${name}`);
  input.addEventListener("input", () => {
    for (const s of targets()) s.note[name] = Number(input.value) / 100;
    drawTune();
  });
  input.addEventListener("change", () => commitTunes(targets()));
}
$("tune-view").addEventListener("pointerdown", pressTune);
$("tune-view").addEventListener("contextmenu", audioMenu);
$("tune").addEventListener("wheel", wheelTune, { passive: false });
// 拍に吸い付いた結果が、見えている範囲の外へ出ないようにする
seekOnPress($("tune-ruler"), (x) => {
  const box = $("tune-ruler").getBoundingClientRect();
  const beat = tuneFrom + ((x - box.x) / box.width) * tuneSpan();
  return Math.min(Math.floor(tuneFrom + tuneSpan()), Math.max(Math.ceil(tuneFrom), beat));
});
// 帯を押している間は、画面を動かさない(指の下がずれてしまう)
$("tune-ruler").addEventListener("pointerdown", () => { tuneSeeking = true; });
for (const type of ["pointerup", "pointercancel"]) window.addEventListener(type, () => { tuneSeeking = false; });
$("tune-view").addEventListener("pointermove", moveTune);
$("tune-view").addEventListener("pointerup", releaseTune);
$("tune-view").addEventListener("pointercancel", releaseTune);
// 2回押すと、その塊だけ元の高さに戻す
$("tune-view").addEventListener("dblclick", (event) => {
  const bounds = $("tune-view").getBoundingClientRect();
  const hit = noteAt(event.clientX - bounds.left, event.clientY - bounds.top);
  const found = hit && shownNotes().find((s) => s.id === hit.id);
  if (!found) return;
  Object.assign(found.note, { shift: 0, correct: 0, flat: 0, smooth: 0 });
  commitTunes([found]);
  drawTune();
});
new ResizeObserver(() => drawTune()).observe($("tune"));

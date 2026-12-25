"use strict";

// マウスで打ち込むための道具: 長さの選択 / 置く場所の下書き / 音の試し聞き
const kLengths = [
  { beats: 0.25, key: "length.16", icon: "note16" },
  { beats: 0.5, key: "length.8", icon: "note8" },
  { beats: 1, key: "length.4", icon: "note4" },
  { beats: 2, key: "length.2", icon: "note2" },
  { beats: 4, key: "length.1", icon: "note1" },
];

function setNoteLength(beats) {
  noteLength = beats;
  store("noteLength", beats);
  for (const button of $("lengths").children) {
    button.setAttribute("aria-pressed", String(Number(button.dataset.beats) === beats));
  }
  hideHover();
}

// ---- 試し聞き ----
// 仮音源と同じ倍音の短い音。止まっている時もすぐ鳴るように画面側で作る
let previewOn = load("preview", true);
let audio = null, wave = null;

function preview(pitch) {
  if (!previewOn || !window.AudioContext) return;
  if (!audio) {
    audio = new AudioContext();
    wave = audio.createPeriodicWave(new Float32Array(4), new Float32Array([0, 1, 0.3, 0.12]), { disableNormalization: true });
  }
  audio.resume();
  const track = rollTrack();
  const level = 0.16 * (track?.volume ?? 1) * (project?.master ?? 1);
  const now = audio.currentTime;
  const tone = audio.createOscillator(), gain = audio.createGain();
  tone.setPeriodicWave(wave);
  tone.frequency.value = 440 * 2 ** ((pitch - 69) / 12);
  gain.gain.setValueAtTime(0, now);
  gain.gain.linearRampToValueAtTime(level, now + 0.005);
  gain.gain.setTargetAtTime(0, now + 0.12, 0.08);
  tone.connect(gain).connect(audio.destination);
  tone.start(now);
  tone.stop(now + 0.6);
}

function showPreviewButton() {
  $("preview").setAttribute("aria-pressed", String(previewOn));
}

// ---- 下書き: 押すとここに、この長さで置かれる ----
function hideHover() {
  $("hover").hidden = true;
  for (const key of $("keys").querySelectorAll(".hovered")) key.classList.remove("hovered");
}

// 画面の座標から、高さと(範囲の先頭からの)拍を求める
function pointOnGrid(event) {
  const box = $("grid").getBoundingClientRect();
  const rows = kHighPitch - kLowPitch + 1;
  return {
    pitch: kHighPitch - Math.min(rows - 1, Math.max(0, Math.floor((event.clientY - box.y) / (box.height / rows)))),
    beat: Math.max(0, snap(((event.clientX - box.x) / box.width) * rollLength())),
  };
}

function showHover(event) {
  if (!rollOpen() || event.buttons || event.target.closest(".note:not(.carried)")) return hideHover();
  const { pitch, beat } = pointOnGrid(event);
  if (beat >= rollLength()) return hideHover();
  const ghost = $("hover");
  const apply = () => placeNote(ghost, [pitch, beat, Math.min(noteLength, rollLength() - beat)]);
  if (ghost.hidden) { ghost.hidden = false; jump(ghost, apply); }
  else apply();
  [...$("keys").children].forEach((key, row) => key.classList.toggle("hovered", row === kHighPitch - pitch));
}

// ホイール: ノートの上では長さを変える(それ以外はいつもどおりのスクロール)
let wheeled = 0;
function onGridWheel(event) {
  if (event.ctrlKey) return;  // 大きさの変更
  const node = event.target.closest(".note:not(.carried):not(.leaving)");
  if (!node) return hideHover();
  event.preventDefault();
  if (event.timeStamp - wheeled < 90) return;
  wheeled = event.timeStamp;
  const note = notes[Number(node.dataset.index)];
  const up = event.deltaY < 0;
  const steps = kLengths.map((l) => l.beats);
  const next = up ? steps.find((b) => b > note[2]) : steps.findLast((b) => b < note[2]);
  if (next === undefined) return;
  note[2] = Math.min(next, rollLength() - note[1]);
  selectedNote = Number(node.dataset.index);
  setNoteLength(next);
  renderNotes();
  sendNotes();
}

// 右ボタンを押したままなぞると、触れたノートを続けて消す
function erase(event) {
  const grid = $("grid");
  let removed = false;
  const wipe = (e) => {
    const node = document.elementFromPoint(e.clientX, e.clientY)?.closest("#notes .note:not(.carried):not(.leaving)");
    if (!node) return;
    notes.splice(Number(node.dataset.index), 1);
    selectedNote = -1;
    removed = true;
    renderNotes();
  };
  grid.classList.add("erasing");
  wipe(event);
  grid.setPointerCapture(event.pointerId);
  grid.addEventListener("pointermove", wipe);
  const end = () => {
    grid.removeEventListener("pointermove", wipe);
    grid.removeEventListener("pointerup", end);
    grid.removeEventListener("pointercancel", end);
    grid.classList.remove("erasing");
    if (removed) sendNotes();
  };
  grid.addEventListener("pointerup", end);
  grid.addEventListener("pointercancel", end);
}

// ---- 大きさ: Ctrl+ホイールで縦、Ctrl+Shift+ホイールで横。指している場所は動かさない ----
const kRowMin = 0.7, kRowMax = 3, kZoomMax = 16;
let rowHeight = load("rowHeight", 1.4), zoomX = load("zoomX", 1);

function applyZoom() {
  $("roll").style.setProperty("--row-h", `${rowHeight}rem`);
  $("roll").style.setProperty("--zoom-x", zoomX);
}

function zoomRoll(event) {
  const scroller = $("roll-scroll");
  const factor = (event.deltaY || event.deltaX) < 0 ? 1.15 : 1 / 1.15;  // Shift中は横の回転として届くことがある
  const within = (value, low, high) => Math.min(high, Math.max(low, value));
  const before = $("grid").getBoundingClientRect();
  const atX = (event.clientX - before.x) / before.width, atY = (event.clientY - before.y) / before.height;
  if (event.shiftKey) store("zoomX", zoomX = within(zoomX * factor, 1, kZoomMax));
  else store("rowHeight", rowHeight = within(rowHeight * factor, kRowMin, kRowMax));
  hideHover();
  applyZoom();
  const after = $("grid").getBoundingClientRect();
  scroller.scrollLeft += after.x + atX * after.width - event.clientX;
  scroller.scrollTop += after.y + atY * after.height - event.clientY;
}

document.addEventListener("wheel", (event) => {
  if (!event.ctrlKey) return;
  event.preventDefault();  // 画面全体が拡大されないようにする
  if (rollOpen() && event.target.closest("#roll-scroll") && (event.deltaY || event.deltaX)) zoomRoll(event);
}, { passive: false });

function buildInput() {
  applyZoom();
  $("lengths").replaceChildren(...kLengths.map((length, i) => {
    const button = element("button", "icon");
    button.type = "button";
    button.dataset.beats = length.beats;
    button.title = `${t(length.key)} (${i + 1})`;
    button.setAttribute("aria-label", button.title);
    button.append(icon(length.icon));
    button.addEventListener("click", () => setNoteLength(length.beats));
    return button;
  }));
  setNoteLength(load("noteLength", 0.5));
  showPreviewButton();
  $("preview").addEventListener("click", () => {
    previewOn = !previewOn;
    store("preview", previewOn);
    showPreviewButton();
  });
  const grid = $("grid");
  grid.addEventListener("pointermove", showHover);
  grid.addEventListener("pointerleave", hideHover);
  grid.addEventListener("pointerdown", hideHover);
  grid.addEventListener("wheel", onGridWheel, { passive: false });
  // 左の鍵盤は押すと鳴る
  $("keys").addEventListener("pointerdown", (event) => {
    const row = [...$("keys").children].indexOf(event.target.closest(".key"));
    if (row >= 0) preview(kHighPitch - row);
  });
}
buildInput();

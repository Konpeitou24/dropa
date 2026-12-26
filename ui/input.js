"use strict";

// マウスで打ち込むための道具: 置く場所の下書き / 音の試し聞き / 大きさの変更
// ---- 試し聞き ----
// 仮音源と同じ倍音の短い音。止まっている時もすぐ鳴るように画面側で作る
let previewOn = load("preview", true);
let audio = null, wave = null;

// pitch は盤の上の高さ。beat の所の移調を足して、実際に鳴る高さで聞かせる
function preview(pitch, beat = focus?.from ?? 0) {
  if (!previewOn || !window.AudioContext) return;
  pitch += soundShift(rollTrack(), beat);
  if (rollTrack()?.drum || rollTrack()?.bass808) return previewPad(rollTrack(), pitch);
  playTone(pitch, rollTrack());
}

// 仮音源の音を1つ鳴らす
function playTone(pitch, track) {
  audio ??= new AudioContext();
  if (!wave) {
    wave = audio.createPeriodicWave(new Float32Array(4), new Float32Array([0, 1, 0.3, 0.12]), { disableNormalization: true });
  }
  audio.resume();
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

// ---- 下書き: 押した所から置かれる(長さは引いて決める) ----
let hoverBeat = null;  // 最後にマウスがあった拍(Ctrl+V の貼り先)

function hideHover() {
  $("hover").hidden = true;
  for (const key of $("keys").querySelectorAll(".hovered")) key.classList.remove("hovered");
}

// 画面の座標から、高さと(範囲の先頭からの)拍を求める
function pointOnGrid(event) {
  const box = $("grid").getBoundingClientRect();
  const rows = rowCount();
  return {
    pitch: pitchOf(Math.min(rows - 1, Math.max(0, Math.floor((event.clientY - box.y) / (box.height / rows))))),
    beat: Math.max(0, snap(((event.clientX - box.x) / box.width) * rollLength())),
  };
}

function showHover(event) {
  if (!rollOpen() || event.buttons || event.target.closest(".note:not(.carried), .aside-area")) return hideHover();
  const { pitch, beat } = pointOnGrid(event);
  if (beat >= rollLength()) return hideHover();
  hoverBeat = focus.from + beat;
  const ghost = $("hover");
  const apply = () => placeNote(ghost, [pitch, beat, kStep]);
  if (ghost.hidden) { ghost.hidden = false; jump(ghost, apply); }
  else apply();
  [...$("keys").children].forEach((key, row) => key.classList.toggle("hovered", row === rowOf(pitch)));
}

// ---- 大きさ: Ctrl+ホイールで縦、Ctrl+Shift+ホイールで横。指している場所は動かさない ----
const kRowMin = 0.7, kRowMax = 3, kZoomMax = 16;
let rowHeight = load("rowHeight", 1.4), zoomX = load("zoomX", 1);
const kDrumZoomMin = 0.6, kDrumZoomMax = 2.5;
let drumZoom = load("drumZoom", 1);  // ドラムの段は鍵盤とは別に覚える

// 横は「最初に表示する小節数」が基準。それより長い範囲は横へ送る(0 はすべて表示)。
// 短い範囲の初めの表示は横いっぱいに引き伸ばさず、1小節の幅を画面の半分までにする
let barsShown = load("barsShown", 8);
const kWidestBars = 2;
function fitZoom() {
  if (!focus) return 1;
  const bars = rollLength() / 4;
  if (bars < kWidestBars) return bars / kWidestBars;
  return barsShown ? Math.max(1, bars / barsShown) : 1;
}
// 横に縮められる下限。短い範囲は、初めの表示の半分まで縮められる
const minZoom = () => (fitZoom() < 1 ? fitZoom() / 2 : 1);
const shownZoom = () => Math.max(minZoom(), zoomX * fitZoom());

function applyBarsShown(count) {
  barsShown = count;
  store("barsShown", count);
  store("zoomX", zoomX = 1);  // 選んだ小節数がそのまま見えるように戻す
  for (const button of document.querySelectorAll("#settings [data-bars]")) {
    button.setAttribute("aria-pressed", String(Number(button.dataset.bars) === count));
  }
  if (rollOpen() && focus) {
    renderRoll();
    $("roll-scroll").scrollLeft = 0;
    placeChords();
  }
}

function applyZoom() {
  $("roll").style.setProperty("--row-h", `${rowHeight}rem`);
  $("roll").style.setProperty("--zoom-x", shownZoom());
  $("roll").style.setProperty("--drum-zoom", drumZoom);
}

function zoomRoll(event, sideways) {
  const scroller = $("roll-scroll");
  const factor = (event.deltaY || event.deltaX) < 0 ? 1.15 : 1 / 1.15;  // Shift中は横の回転として届くことがある
  const within = (value, low, high) => Math.min(high, Math.max(low, value));
  const before = $("grid").getBoundingClientRect();
  const atX = (event.clientX - before.x) / before.width, atY = (event.clientY - before.y) / before.height;
  if (sideways) store("zoomX", zoomX = within(shownZoom() * factor, minZoom(), Math.max(kZoomMax, fitZoom())) / fitZoom());
  else if (drumRoll) store("drumZoom", drumZoom = within(drumZoom * factor, kDrumZoomMin, kDrumZoomMax));
  else store("rowHeight", rowHeight = within(rowHeight * factor, kRowMin, kRowMax));
  hideHover();
  applyZoom();
  placeAround();
  const after = $("grid").getBoundingClientRect();
  scroller.scrollLeft += after.x + atX * after.width - event.clientX;
  scroller.scrollTop += after.y + atY * after.height - event.clientY;
}

document.addEventListener("wheel", (event) => {
  if (event.ctrlKey) event.preventDefault();  // 画面全体が拡大されないようにする
  const action = wheelAction(wheelChord(event));
  if (!action || !rollOpen() || !event.target.closest("#roll-scroll") || !(event.deltaY || event.deltaX)) return;
  event.preventDefault();
  if (action === "wheel.scrollX") $("roll-scroll").scrollLeft += event.deltaY || event.deltaX;
  else zoomRoll(event, action === "wheel.zoomX");
}, { passive: false });

function buildInput() {
  for (const button of document.querySelectorAll("#settings [data-bars]")) {
    button.addEventListener("click", () => applyBarsShown(Number(button.dataset.bars)));
    button.setAttribute("aria-pressed", String(Number(button.dataset.bars) === barsShown));
  }
  applyZoom();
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
  grid.addEventListener("wheel", hideHover, { passive: true });  // スクロールしたら下書きは消す
  // 左の鍵盤は押すと鳴る
  $("keys").addEventListener("pointerdown", (event) => {
    const row = [...$("keys").children].indexOf(event.target.closest(".key, .pad"));
    if (row >= 0) preview(pitchOf(row));
  });
}
buildInput();

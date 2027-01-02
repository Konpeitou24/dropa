"use strict";

// マウスで打ち込むための道具: 置く場所の下書き / 音の試し聞き / 大きさの変更
// ---- 試し聞き ----
// 音は再生と同じ C++ 側で鳴らす。画面は「どのトラックの、どの高さ」だけを頼む
let previewOn = load("preview", true);

// pitch は盤の上の高さ(= 実際に鳴る高さ)
function preview(pitch, velocity) {
  // コードは、押さえた形で鳴らす
  if (isChordRow(pitch)) {
    const chord = chordTones(pitch);
    return audition(chord[0], rollTrack(), velocity, chord);
  }
  audition(pitch, rollTrack(), velocity);
}

// velocity(1〜127)を渡さない時は、ふつうの強さ
function audition(pitch, track, velocity, chord) {
  if (!previewOn) return;
  if (track?.bass808 && !track.drum) flashBass(track.id);
  send({ type: "audition", id: track?.id ?? 0, pitch, velocity, chord });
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

const keyList = () => [...$("keys").querySelectorAll(".key, .pad")];

// 画面の座標から、高さと(範囲の先頭からの)拍を求める
function pointOnGrid(event) {
  const box = $("grid").getBoundingClientRect();
  return {
    pitch: pitchOf(rowAt(event.clientY)),
    beat: Math.max(0, snap(((event.clientX - box.x) / box.width) * rollLength())),
  };
}

function showHover(event) {
  if (!rollOpen() || event.buttons || event.target.closest(".note:not(.carried), .aside-area")) return hideHover();
  const { pitch, beat } = pointOnGrid(event);
  if (beat >= rollLength()) return hideHover();
  hoverBeat = focus.from + beat;
  const ghost = $("hover");
  const apply = () => placeNote(ghost, [pitch, beat, drumRoll ? kStep : snapStep]);
  if (ghost.hidden) { ghost.hidden = false; jump(ghost, apply); }
  else apply();
  keyList().forEach((key, row) => key.classList.toggle("hovered", row === rowOf(pitch)));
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
// 横はフォーカスの幅より小さく縮められる(空いた両側には、前後の音が薄く出る)。下限は画面に32小節
const kMostBars = 32;
const minZoom = () => (focus ? Math.min(fitZoom() / 2, rollLength() / 4 / kMostBars) : 1);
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

// 拡大縮小の間は、滑る動きを切る。残すと、ノートだけが段や線より遅れて暴れて見える
let zoomTimer = 0;
function holdNotes() {
  $("roll").classList.add("zooming");
  clearTimeout(zoomTimer);
  zoomTimer = setTimeout(() => $("roll").classList.remove("zooming"), 150);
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
  holdNotes();
  applyZoom();
  $("grid").classList.toggle("long", rollLength() / shownZoom() > 32);  // 多く見える時は16分の線を省く
  placeAround();
  window.refreshFollow?.();
  const after = $("grid").getBoundingClientRect();
  scroller.scrollLeft += after.x + atX * after.width - event.clientX;
  scroller.scrollTop += after.y + atY * after.height - event.clientY;
}

// 横に送る。端まで来てからさらに回すと、フォーカスごと1小節ずれる(幅は保つ)
const kWheelBar = 80;  // 1小節ずらすのに必要な回し量(マウスの1目盛りは100ほど。タッチパッドは少しずつ届くので貯める)
let pushed = 0;
function scrollRoll(delta) {
  const scroller = $("roll-scroll"), max = scroller.scrollWidth - scroller.clientWidth;
  const side = Math.sign(delta);
  if (side > 0 ? scroller.scrollLeft < max - 1 : scroller.scrollLeft > 0) {
    pushed = 0;
    scroller.scrollLeft += delta;
    return;
  }
  if (holding || $("roll").classList.contains("following")) return;
  pushed = Math.sign(pushed) === side ? pushed + delta : delta;
  if (Math.abs(pushed) < kWheelBar) return;
  pushed = 0;
  if (side < 0 && focus.from < 4) return;  // 曲の頭より前は無い
  setFocus(focus.track, focus.from + side * 4, focus.to + side * 4);
  openRoll();
  // 進んできた側の端を見せたままにする(続けて回せる)
  scroller.scrollLeft = side > 0 ? scroller.scrollWidth - scroller.clientWidth : 0;
}

document.addEventListener("wheel", (event) => {
  if (event.ctrlKey) event.preventDefault();  // 画面全体が拡大されないようにする
  const action = wheelAction(wheelChord(event));
  if (!action || !rollOpen() || !event.target.closest("#roll-scroll") || !(event.deltaY || event.deltaX)) return;
  event.preventDefault();
  if (action === "wheel.scrollX") scrollRoll(event.deltaY || event.deltaX);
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
    const row = keyList().indexOf(event.target.closest(".key, .pad"));
    if (row >= 0) preview(pitchOf(row));
  });
}
buildInput();

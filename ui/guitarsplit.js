"use strict";
// ギターの盤は、上のコードの指板と下の奏法の段を別々の枠にして、それぞれ単独で縦に送る。
// 盤は1枚のまま、段・音・帯を枠の位置へずらして、枠の外を切り落とす(css/guitar.css)。
// コードを畳んだ時と「メロディ」は、分けずにふつうにスクロールする
const split = { on: false, a: 0, b: 0, h: 0, m: 0, top: 0, bottom: 0, gap: 0 };
const kShare = 0.56;  // 低い画面で、コードの枠が取る割合

const chordCount = () => kChordKeys.length;
const paneClamp = (value, max) => Math.max(0, Math.min(value, max));

function makePane(which) {
  const bar = element("div", "split-bar");
  bar.hidden = true;
  bar.append(element("i"));
  bar.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.preventDefault();
    const from = split[which], per = paneSize(which).all / paneSize(which).view;
    drag(bar, event, (dx, dy) => { split[which] = from + dy * per; layoutSplit(); });
  });
  $("roll").append(bar);
  return bar;
}
const splitBars = { a: makePane("a"), b: makePane("b") };
for (const node of [$("keys"), $("grid")]) {
  for (const name of ["a", "b"]) node.append(element("div", `split-frame ${name}`));
}

const paneSize = (which) => (which === "a"
  ? { all: chordCount() * split.h, view: split.top, from: split.m }
  : { all: kHandRows.length * split.h, view: split.bottom, from: split.m + split.top + split.gap });

// 画面の縦位置が、どちらの枠か("a" = コード、"b" = 奏法)
const paneAt = (clientY) => (clientY - $("grid").getBoundingClientRect().top < split.m + split.top + split.gap / 2 ? "a" : "b");

function layoutSplit() {
  const scroller = $("roll-scroll"), roll = $("roll");
  split.on = chordRowsOn() && !chordsFolded && $("rows").children.length === chordCount() + kHandRows.length;
  roll.classList.toggle("split", split.on);
  for (const bar of Object.values(splitBars)) bar.hidden = !split.on;
  if (!split.on) return;
  scroller.scrollTop = 0;
  const rem = parseFloat(getComputedStyle(document.documentElement).fontSize);
  // 段の高さ・弦の太さ・送り位置は画面の1画素の倍数にそろえる。半端だと、線の太さが段ごとに変わる
  const pixel = 1 / devicePixelRatio, snap = (value) => Math.round(value / pixel) * pixel;
  roll.style.setProperty("--pixel", `${pixel}px`);
  split.h = $("rows").firstElementChild.getBoundingClientRect().height;
  split.m = snap(0.3 * rem);
  split.gap = snap(0.6 * rem);
  const room = scroller.clientHeight - split.m * 2 - split.gap;
  if (room <= 0 || !split.h) return;
  const chords = chordCount() * split.h, hands = kHandRows.length * split.h;
  split.top = Math.min(chords, Math.max(room - hands, room * kShare));
  split.bottom = Math.min(hands, room - split.top);
  split.top = snap(split.top);
  split.bottom = snap(split.bottom);
  split.a = snap(paneClamp(split.a, chords - split.top));
  split.b = snap(paneClamp(split.b, hands - split.bottom));
  const set = (name, value) => scroller.style.setProperty(name, `${value}px`);
  set("--a", split.a);
  set("--b", split.b);
  set("--top", split.top);
  set("--bottom", split.bottom);
  set("--ya", split.m - split.a);
  set("--yb", paneSize("b").from - split.b - chords);
  set("--bfrom", paneSize("b").from);
  // ひし形と切り替えの帯は自分の形で切り抜いているので、枠の外へ出たら隠す
  for (const node of document.querySelectorAll("#grid :is(.mark, .hold)")) node.classList.toggle("outside", outsidePane(node));
  for (const [name, bar] of Object.entries(splitBars)) {
    const { all, view, from } = paneSize(name);
    bar.hidden = all <= view + 0.5;
    bar.style.top = `${scroller.offsetTop + from}px`;
    bar.style.height = `${view}px`;
    bar.firstChild.style.top = `${(split[name] / all) * 100}%`;
    bar.firstChild.style.height = `${(view / all) * 100}%`;
  }
}

// 段の真ん中が、その段の枠の外にあるか
function outsidePane(node) {
  const row = Number(node.style.getPropertyValue("--row"));
  const name = row < chordCount() ? "a" : "b";
  const middle = (row - (name === "a" ? 0 : chordCount()) + 0.5) * split.h - split[name];
  return middle < 0 || middle > paneSize(name).view;
}
const hiddenByPane = (node) => split.on && outsidePane(node);

// 段の1つ分の高さと、画面の縦位置にある段
const rowPixels = () => (split.on ? split.h : $("grid").getBoundingClientRect().height / rowCount());
function splitRow(clientY) {
  const name = paneAt(clientY), { view, from } = paneSize(name);
  const y = clientY - $("grid").getBoundingClientRect().top - from;
  const row = Math.floor((Math.max(0, Math.min(view - 1, y)) + split[name]) / split.h);
  return name === "a" ? row : chordCount() + row;
}

// 開いた時: コードの枠は置いてある音の高さ(無ければ真ん中)を、奏法の枠は先頭を見せる
function revealGuitar() {
  layoutSplit();
  if (!split.on) return;
  const tones = notes.filter((n) => inChordBand(n[0]));
  const middle = tones.length ? Math.round(tones.reduce((sum, n) => sum + n[0], 0) / tones.length) : 48;
  split.a = (rowOf(middle) + 0.5) * split.h - split.top / 2;
  split.b = 0;
  layoutSplit();
}

// 中ボタンで掴んで動かす時の、縦の送り先
const splitPane = (clientY) => {
  if (!split.on) return null;
  const name = paneAt(clientY);
  return { get scrollTop() { return split[name]; }, set scrollTop(value) { split[name] = value; layoutSplit(); } };
};

$("roll-scroll").addEventListener("wheel", (event) => {
  if (!split.on || wheelAction(wheelChord(event)) || Math.abs(event.deltaX) > Math.abs(event.deltaY)) return;
  event.preventDefault();
  split[paneAt(event.clientY)] += event.deltaY * (event.deltaMode === 1 ? split.h : 1);
  layoutSplit();
}, { passive: false });
for (const node of [$("roll-scroll"), $("rows")]) new ResizeObserver(layoutSplit).observe(node);

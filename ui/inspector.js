"use strict";

// トラックインスペクタ。行の「…」で開き、外を押すと閉じる。別のトラックを押した時は、開いたままそちらを映す。
// いつもと違う値(音量・定位・SWING)があると「…」が白くなる
let inspected = null;  // 開いているトラックの id
let inspector = null;

const inspectedTrack = () => project?.tracks.find((track) => track.id === inspected);
const changedTrack = (track) => Math.abs((track.volume ?? 1) - 1) > 0.001 || !!track.pan || (!!track.drum && !!track.swing);

// 値の行: 横に引く。ダブルクリックで元の値へ
function inspectorRow(key, { min, max, rest, text, read, write }) {
  const node = element("label", "inspect-row");
  const slider = element("input");
  slider.type = "range";
  slider.min = min;
  slider.max = max;
  slider.step = "any";
  const output = element("output");
  node.dataset.key = key;
  const back = resetButton(() => { slider.value = rest; set(true); });
  node.append(element("span", "", t(key)), slider, output, back);
  const show = () => {
    const track = inspectedTrack();
    if (!track) return;
    if (!slider.matches(":active")) slider.value = read(track);
    const value = Number(slider.value);
    slider.style.setProperty("--at", (value - min) / (max - min));
    slider.style.setProperty("--rest", (rest - min) / (max - min));
    output.textContent = text(value);
    node.classList.toggle("changed", Math.abs(value - rest) > 0.001);
  };
  const set = (commit) => { const track = inspectedTrack(); if (track) write(track, Number(slider.value), commit); show(); };
  slider.addEventListener("input", () => set(false));
  slider.addEventListener("change", () => set(true));
  slider.addEventListener("dblclick", () => { slider.value = rest; set(true); });
  return { node, show };
}

function writeChannel(track, change, commit) {
  Object.assign(track, change);
  const { id, volume, pan, mute, solo } = track;
  send({ type: "setChannel", id, volume, pan, mute, solo, commit });
  showMore();
}

function buildInspector() {
  const node = element("div");
  node.id = "inspector";
  node.setAttribute("role", "dialog");
  const title = element("h3");
  const rows = [
    inspectorRow("inspect.volume", { min: 0, max: 1, rest: fromGain(1), text: (v) => gainText(toGain(v)),
      read: (track) => fromGain(track.volume ?? 1), write: (track, v, commit) => writeChannel(track, { volume: toGain(v) }, commit) }),
    inspectorRow("inspect.pan", { min: -1, max: 1, rest: 0, text: (v) => (Math.abs(v) < 0.005 ? "C" : `${v < 0 ? "L" : "R"}${Math.round(Math.abs(v) * 100)}`),
      read: (track) => track.pan ?? 0, write: (track, v, commit) => writeChannel(track, { pan: Math.abs(v) < 0.02 ? 0 : v }, commit) }),
    inspectorRow("inspect.swing", { min: 0, max: 1, rest: 0, text: (v) => `${Math.round(v * 100)}%`,
      read: (track) => track.swing ?? 0, write: (track, v, commit) => { track.swing = v; send({ type: "setSwing", id: track.id, value: v, commit }); showMore(); } }),
  ];
  node.append(title, ...rows.map((part) => part.node));
  node.show = () => {
    const track = inspectedTrack();
    title.textContent = track.name || defaultName(track);
    node.dataset.color = (track.id - 1) % 6;
    rows[2].node.hidden = !track.drum;
    for (const part of rows) part.show();
  };
  return node;
}

// 行の横(時間軸の上)に出す。下がはみ出す時は、上へずらす
function placeInspector() {
  const head = document.querySelector(`.track[data-id="${inspected}"] .track-head`);
  if (!head) return;
  const box = head.getBoundingClientRect();
  const { offsetWidth: width, offsetHeight: height } = inspector;
  inspector.style.left = `${Math.max(4, Math.min(box.right + 6, innerWidth - width - 4))}px`;
  inspector.style.top = `${Math.max(4, Math.min(box.top, innerHeight - height - 4))}px`;
}

function showMore() {
  for (const item of document.querySelectorAll(".track:not(.leaving)")) {
    const track = project?.tracks.find((other) => other.id === Number(item.dataset.id));
    const button = item.querySelector(".more");
    if (!track || !button) continue;
    button.classList.toggle("changed", changedTrack(track));
    button.setAttribute("aria-expanded", String(track.id === inspected));
  }
}

function openInspector(id) {
  const fresh = !inspector;
  inspected = id;
  if (!inspectedTrack()) return closeInspector();
  inspector ??= buildInspector();
  if (fresh) document.body.append(inspector);
  inspector.show();
  placeInspector();
  if (fresh) animate(inspector, [{ opacity: 0, transform: "translateX(-0.5rem)" }, { opacity: 1, transform: "none" }], 140);
  showMore();
}

function closeInspector() {
  inspected = null;
  inspector?.remove();
  inspector = null;
  showMore();
}

// 曲が描き直された時(元に戻す・消した・開き直した)
function syncInspector() {
  if (!inspector) return showMore();
  if (!inspectedTrack()) return closeInspector();
  inspector.show();
  placeInspector();
  showMore();
}

document.addEventListener("pointerdown", (event) => {
  if (!inspector || !(event.target instanceof Element) || inspector.contains(event.target) || event.target.closest(".more")) return;
  const item = event.target.closest(".track");
  if (item && Number(item.dataset.id) !== inspected) openInspector(Number(item.dataset.id));
  else closeInspector();
}, true);
document.addEventListener("keydown", (event) => {
  if (inspector && event.key === "Escape") { event.stopPropagation(); closeInspector(); }
}, true);
window.addEventListener("resize", () => { if (inspector) placeInspector(); });
$("tracks").addEventListener("scroll", () => { if (inspector) placeInspector(); });

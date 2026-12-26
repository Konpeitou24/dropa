"use strict";

// 808ベースの操作パネル。実機のような立体の筐体を SVG で描くので、どの大きさでも崩れない。
// つまみの位置は 0〜1。離した時に C++ へ送る(1回の操作が、元に戻す1回になる)
const bassKnobs = [
  { key: "decay", initial: 0.7759, text: (v) => `${(0.2 * 30 ** v).toFixed(2)} s` },
  { key: "punch", initial: 0.4333, text: (v) => `${Math.round(v * 100)} %` },
  { key: "attack", initial: 0.44, text: (v) => `${Math.round(v * 100)} %` },
  { key: "drive", initial: 0.4182, text: (v) => `${Math.round(v * 100)} %` },
  { key: "tone", initial: 0.6941, text: (v) => `${Math.round(400 * 20 ** v)} Hz` },
];
const bassPanel = { node: null, id: null, values: [], open: load("bassPanelOpen", true), x: 0, y: 0 };
const knobsOf = (track) => track.knobs808 ?? bassKnobs.map((knob) => knob.initial);
const bassKey = (track, pitch) => `808-${pitch}-${knobsOf(track).map((v) => v.toFixed(3)).join("-")}`;

function svg(tag, attributes = {}, ...children) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, value);
  node.append(...children);
  return node;
}

const bassDefs = `
<linearGradient id="b-face" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#4a4d55"/><stop offset=".08" stop-color="#32343b"/><stop offset="1" stop-color="#18191d"/></linearGradient>
<linearGradient id="b-wood" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#3b1f12"/><stop offset=".35" stop-color="#8a5230"/><stop offset=".65" stop-color="#6a3b21"/><stop offset="1" stop-color="#2c160c"/></linearGradient>
<linearGradient id="b-strip" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f4f5f7"/><stop offset=".5" stop-color="#a9adb6"/><stop offset="1" stop-color="#d5d8de"/></linearGradient>
<linearGradient id="b-skirt" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#777b84"/><stop offset=".45" stop-color="#2a2c31"/><stop offset="1" stop-color="#08090a"/></linearGradient>
<radialGradient id="b-cap" cx=".35" cy=".28" r=".85"><stop offset="0" stop-color="#fbfcfd"/><stop offset=".4" stop-color="#b9bdc6"/><stop offset="1" stop-color="#5d616a"/></radialGradient>
<linearGradient id="b-pad" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ff8a6a"/><stop offset="1" stop-color="#b8321c"/></linearGradient>`;

function screw(x, y, turn) {
  return svg("g", { transform: `translate(${x} ${y}) rotate(${turn})` },
    svg("circle", { r: 7, fill: "url(#b-cap)", stroke: "#000", "stroke-opacity": .6 }),
    svg("path", { d: "M-4.5 0H4.5", stroke: "#3a3d44", "stroke-width": 2, "stroke-linecap": "round" }));
}

function bassKnob(knob, index, x) {
  const group = svg("g", { class: "bass-knob", transform: `translate(${x} 160)`, tabindex: 0, role: "slider",
    "data-knob": knob.key, "aria-label": t(`bass.${knob.key}`), "aria-valuemin": 0, "aria-valuemax": 100 });
  for (let i = 0; i <= 10; i++) {
    group.append(svg("line", { x1: 0, y1: -51, x2: 0, y2: i % 5 ? -55 : -58, stroke: "#c9ccd3", "stroke-width": i % 5 ? 1 : 2, transform: `rotate(${-135 + i * 27})` }));
  }
  const grip = svg("g", { class: "bass-turn" });
  for (let i = 0; i < 30; i++) grip.append(svg("line", { x1: 0, y1: -44, x2: 0, y2: -38, stroke: "#000", "stroke-opacity": .55, "stroke-width": 2.5, transform: `rotate(${i * 12})` }));
  const mark = svg("g", { class: "bass-turn" }, svg("line", { x1: 0, y1: -30, x2: 0, y2: -11, stroke: "#f47321", "stroke-width": 5, "stroke-linecap": "round" }));
  // 影と光は固定して、溝と指標だけを回す(光の向きが変わらないので、立体に見える)
  group.append(
    svg("ellipse", { cx: 5, cy: 11, rx: 46, ry: 45, fill: "#000", opacity: .55, filter: "blur(5px)" }),
    svg("circle", { r: 45, fill: "url(#b-skirt)" }), grip,
    svg("circle", { r: 34, fill: "url(#b-skirt)", transform: "rotate(180)" }),
    svg("circle", { r: 31, fill: "url(#b-cap)" }), mark,
    svg("text", { y: 78, class: "bass-label" }, t(`bass.${knob.key}`)));

  const set = (value) => { bassPanel.values[index] = Math.min(1, Math.max(0, value)); showKnob(index, true); };
  const commit = () => send({ type: "set808", id: bassPanel.id, knob: index, value: bassPanel.values[index] });
  group.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.preventDefault();
    group.focus();
    const from = bassPanel.values[index], y = event.clientY;
    group.setPointerCapture(event.pointerId);
    showKnob(index, true);
    const move = (e) => set(from + (y - e.clientY) / (e.shiftKey ? 900 : 180));
    group.addEventListener("pointermove", move);
    group.addEventListener("lostpointercapture", () => {
      group.removeEventListener("pointermove", move);
      if (bassPanel.values[index] !== from) { commit(); auditionBass(); }
    }, { once: true });
  });
  group.addEventListener("dblclick", () => { set(knob.initial); commit(); auditionBass(); });
  group.addEventListener("wheel", (event) => {
    event.preventDefault();
    set(bassPanel.values[index] - Math.sign(event.deltaY) * 0.03);
    commit();
  }, { passive: false });
  group.addEventListener("keydown", (event) => {
    const step = { ArrowUp: .02, ArrowRight: .02, ArrowDown: -.02, ArrowLeft: -.02 }[event.key];
    if (!step) return;
    event.preventDefault();
    event.stopPropagation();
    set(bassPanel.values[index] + step);
    commit();
  });
  return group;
}

function showKnob(index, onScreen) {
  const knob = bassKnobs[index], value = bassPanel.values[index];
  const node = bassPanel.node.querySelector(`[data-knob="${knob.key}"]`);
  for (const part of node.querySelectorAll(".bass-turn")) part.setAttribute("transform", `rotate(${-135 + value * 270})`);
  node.setAttribute("aria-valuenow", Math.round(value * 100));
  node.setAttribute("aria-valuetext", knob.text(value));
  if (onScreen) bassPanel.node.querySelector(".bass-lcd").textContent = `${t(`bass.${knob.key}`)}  ${knob.text(value)}`;
}

function auditionBass() {
  const track = trackOf(bassPanel.id);
  if (track) previewPad({ ...track, knobs808: [...bassPanel.values] }, 36);
}

function flashBass(id) {
  const led = bassPanel.node?.querySelector(".bass-led");
  if (led && id === bassPanel.id) led.animate([{ fill: "#ff5a3c" }, { fill: "#4a1a14" }], { duration: 450 });
}

function buildBassPanel() {
  const node = element("div", null);
  node.id = "bass-panel";
  const picture = svg("svg", { viewBox: "0 0 720 280", role: "group", "aria-label": t("sound.808") });
  picture.innerHTML = `<defs>${bassDefs}</defs>
    <rect width="720" height="280" rx="14" fill="url(#b-wood)"/>
    <rect x="26" y="6" width="668" height="268" rx="7" fill="url(#b-face)" stroke="#000" stroke-width="2"/>
    <rect x="28" y="8" width="664" height="2" fill="#fff" opacity=".25"/>
    <rect x="26" y="50" width="668" height="6" fill="url(#b-strip)"/>
    <rect x="26" y="56" width="668" height="3" fill="#f47321"/>
    <g class="bass-logo" transform="translate(66 12)"><path d="M15 0C15 0 30 15 30 23a15 14 0 0 1-30 0C0 15 15 0 15 0Z"/><path class="bass-logo-wave" d="M5 24q5-8 10 0t10 0"/></g>
    <text x="102" y="42" class="bass-brand">Dropa</text><text x="222" y="39" class="bass-model">DR-808 BASS</text>
    <rect x="404" y="14" width="208" height="30" rx="4" fill="#0b1a12" stroke="#000" stroke-width="2"/>
    <text x="508" y="34" class="bass-lcd"></text>`;
  picture.append(screw(48, 28, 25), screw(672, 28, -40), screw(48, 254, -15), screw(672, 254, 60));
  picture.append(...bassKnobs.map((knob, index) => bassKnob(knob, index, 92 + index * 116)));
  const pad = svg("g", { class: "bass-pad", role: "button", tabindex: 0, "aria-label": t("bass.play") },
    svg("rect", { x: 646, y: 118, width: 36, height: 88, rx: 6, fill: "#000", opacity: .5 }),
    svg("rect", { class: "bass-pad-top", x: 644, y: 112, width: 36, height: 86, rx: 6, fill: "url(#b-pad)", stroke: "#5c140a" }),
    svg("text", { x: 662, y: 238, class: "bass-label" }, t("bass.play")));
  pad.addEventListener("pointerdown", auditionBass);
  pad.addEventListener("keydown", (event) => {
    if (event.key !== "Enter" && event.key !== " ") return;
    event.preventDefault();
    event.stopPropagation();
    auditionBass();
  });
  picture.append(pad, svg("circle", { cx: 630, cy: 29, r: 6, class: "bass-led", stroke: "#000", "stroke-width": 2 }));
  const close = svg("g", { class: "bass-close", role: "button", tabindex: 0, "aria-label": t("bass.hide") },
    svg("rect", { x: 640, y: 15, width: 18, height: 28, fill: "transparent" }),
    svg("path", { d: "M644 24l10 10M654 24l-10 10", stroke: "#c9ccd3", "stroke-width": 2, "stroke-linecap": "round" }));
  close.addEventListener("click", () => toggleBassPanel(false));
  picture.append(close);
  node.append(picture);
  node.addEventListener("pointerdown", (event) => {  // 上の帯を持って動かせる
    if (event.target.closest(".bass-knob, .bass-pad, .bass-close")) return;
    const box = node.getBoundingClientRect();
    if (event.clientY - box.top > box.height * 0.2) return;
    const fromX = event.clientX - bassPanel.x, fromY = event.clientY - bassPanel.y;
    node.setPointerCapture(event.pointerId);
    const move = (e) => placeBassPanel(e.clientX - fromX, e.clientY - fromY);
    node.addEventListener("pointermove", move);
    node.addEventListener("lostpointercapture", () => node.removeEventListener("pointermove", move), { once: true });
  });
  document.body.append(node);
  return node;
}

// 画面の外には出さない
function placeBassPanel(x, y) {
  const node = bassPanel.node, maxX = Math.max(0, (innerWidth - node.offsetWidth) / 2);
  bassPanel.x = Math.min(maxX, Math.max(-maxX, x));
  bassPanel.y = Math.min(8, Math.max(-(innerHeight - node.offsetHeight - 16), y));
  node.style.translate = `calc(-50% + ${bassPanel.x}px) ${bassPanel.y}px`;
}

// 鍵盤画面に出ているトラックに合わせる。track が null なら隠す
function syncBassPanel(track) {
  const has = !!track && !track.drum && !!track.bass808;
  const button = $("instrument-ui");
  button.hidden = !has;
  button.setAttribute("aria-pressed", String(bassPanel.open));
  if (!has || !bassPanel.open) {
    bassPanel.node?.remove();
    bassPanel.node = null;
    return;
  }
  const fresh = !bassPanel.node || bassPanel.id !== track.id;
  bassPanel.node ??= buildBassPanel();
  bassPanel.id = track.id;
  bassPanel.values = [...knobsOf(track)];
  bassKnobs.forEach((knob, index) => showKnob(index, false));
  if (fresh) bassPanel.node.querySelector(".bass-lcd").textContent = trackName(track);
  placeBassPanel(bassPanel.x, bassPanel.y);
}

function toggleBassPanel(open = !bassPanel.open) {
  bassPanel.open = open;
  store("bassPanelOpen", open);
  syncBassPanel(rollTrack());
}

$("instrument-ui").addEventListener("click", () => toggleBassPanel());

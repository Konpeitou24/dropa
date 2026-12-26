"use strict";

// 808ベースの操作パネル。立体は bass808shader.js が描き、ここは表面の印字と操作を受け持つ。
// 筐体の中の表記は、実機と同じく英語。つまみの位置は 0〜1。離した時に C++ へ送る(1回の操作が、元に戻す1回になる)
const bassKnobs = [
  { key: "decay", label: "DECAY", initial: 0.7759, text: (v) => `${(0.2 * 30 ** v).toFixed(2)} s` },
  { key: "punch", label: "PUNCH", initial: 0.4333, text: (v) => `${Math.round(v * 100)} %` },
  { key: "attack", label: "ATTACK", initial: 0.44, text: (v) => `${Math.round(v * 100)} %` },
  { key: "drive", label: "DRIVE", initial: 0.4182, text: (v) => `${Math.round(v * 100)} %` },
  { key: "tone", label: "TONE", initial: 0.6941, text: (v) => `${Math.round(400 * 20 ** v)} Hz` },
];
const bassPanel = { node: null, id: null, values: [], open: load("bassPanelOpen", true), x: 0, y: 0,
  renderer: null, print: null, lcd: "", press: 0, led: 0, frame: 0, regions: [] };
const knobsOf = (track) => track.knobs808 ?? bassKnobs.map((knob) => knob.initial);
const bassKey = (track, pitch) => `808-${pitch}-${knobsOf(track).map((v) => v.toFixed(3)).join("-")}`;
const knobX = (index) => -250 + index * 112;
const kKnobY = -16;

function svg(tag, attributes = {}, ...children) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, value);
  node.append(...children);
  return node;
}

// ---- 表面の印字(2倍の解像度の画像にして、立体の面に貼る) ----
function printBassFace() {
  const g = bassPanel.print.getContext("2d");
  g.setTransform(2, 0, 0, 2, 720, 300);  // 原点を中心に。下が +y
  g.clearRect(-360, -150, 720, 300);
  const words = (text, x, y, font, color, align = "center", spacing = 0) => {
    Object.assign(g, { font, fillStyle: color, textAlign: align, textBaseline: "middle", letterSpacing: `${spacing}px` });
    g.fillText(text, x, y);
  };
  g.fillStyle = "#f47321";
  g.fillRect(-336, -78, 672, 6);
  g.fillStyle = "#d8dade";
  g.fillRect(-336, -68, 672, 1.5);
  // ロゴ: アプリのアイコン(icon.svg)の雫。星は省き、色だけ筐体に合わせる
  g.save();
  g.translate(-295, -130);
  g.scale(0.073, 0.073);
  g.translate(-100, -80);
  g.fillStyle = "#ffc48a";
  g.fill(new Path2D("M300 80L333 172.5L119.6 623.5A177 177 0 0 1 117 466Z"));
  g.fillStyle = "#f47321";
  g.fill(new Path2D("M340.7 194.3L443.7 482.5A177 177 0 0 1 129.7 640Z"));
  g.restore();
  words("Dropa", -256, -105, "italic 900 38px 'Segoe UI', sans-serif", "#f47321", "left", -0.5);
  words("DR-808", -128, -112, "800 17px 'Segoe UI', sans-serif", "#e4e6ea", "left", 2);
  words("BASS SYNTHESIZER", -128, -95, "600 9px 'Segoe UI', sans-serif", "#a3a7b0", "left", 1.6);
  words(bassPanel.lcd, 150, -105, "700 17px Consolas, monospace", "#6dffac", "center", 1);
  g.strokeStyle = "#c9ccd3";
  g.lineWidth = 2;
  g.beginPath();
  g.moveTo(303, -112); g.lineTo(315, -100); g.moveTo(315, -112); g.lineTo(303, -100);
  g.stroke();
  // 目盛りと名前
  bassKnobs.forEach((knob, index) => {
    for (let i = 0; i <= 10; i++) {
      const a = ((-135 + i * 27) * Math.PI) / 180, out = i % 5 ? 53 : 56;
      g.strokeStyle = i % 5 ? "#8c9099" : "#e4e6ea";
      g.lineWidth = i % 5 ? 1.2 : 2;
      g.beginPath();
      g.moveTo(knobX(index) + 48 * Math.sin(a), -kKnobY - 48 * Math.cos(a));
      g.lineTo(knobX(index) + out * Math.sin(a), -kKnobY - out * Math.cos(a));
      g.stroke();
    }
    words(knob.label, knobX(index), 90, "700 14px 'Segoe UI', sans-serif", "#e4e6ea", "center", 2.5);
  });
  words("TEST", 296, 90, "700 13px 'Segoe UI', sans-serif", "#e4e6ea", "center", 2);
  words("LOW END MODULE", 0, 122, "600 9px 'Segoe UI', sans-serif", "#6f737c", "center", 4);
}

// 次の画面更新で描く。region が無ければ全体。同じ更新の間の頼みは、まとめて描く
function drawBass(region = null) {
  if (!bassPanel.renderer) return;
  bassPanel.regions.push(region);
  bassPanel.frame ||= requestAnimationFrame(() => {
    const state = { knobs: bassPanel.values, press: bassPanel.press, led: bassPanel.led };
    const regions = bassPanel.regions.includes(null) ? [null] : bassPanel.regions;
    for (const part of regions) bassPanel.renderer.draw(state, part);
    bassPanel.regions = [];
    bassPanel.frame = 0;
  });
}

function showLcd(text) {
  if (bassPanel.lcd === text) return;
  bassPanel.lcd = text;
  if (!bassPanel.renderer) return;
  printBassFace();
  bassPanel.renderer.upload();
  drawBass([46, 80, 208, 52]);  // 画面の所だけ
}

// ---- 操作(立体の上に重ねた、見えない当たり判定) ----
function bassKnob(knob, index) {
  const y = -(kKnobY + BASS_TILT * 30);  // 胴の中ほどが画面で見える高さ
  const group = svg("g", { class: "bass-knob", transform: `translate(${knobX(index)} ${y})`, tabindex: 0, role: "slider",
    "data-knob": knob.key, "aria-label": knob.label, "aria-valuemin": 0, "aria-valuemax": 100 },
  svg("circle", { r: 46 }));
  const set = (value) => { bassPanel.values[index] = Math.min(1, Math.max(0, value)); showKnob(index, true); };
  const commit = () => send({ type: "set808", id: bassPanel.id, knob: index, value: bassPanel.values[index] });
  group.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.preventDefault();
    group.focus({ focusVisible: false });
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
  node.setAttribute("aria-valuenow", Math.round(value * 100));
  node.setAttribute("aria-valuetext", knob.text(value));
  if (!onScreen) return;
  showLcd(`${knob.label}  ${knob.text(value)}`);
  drawBass([knobX(index) - 68, kKnobY - 60, 136, 140]);
}

function auditionBass() {
  const track = trackOf(bassPanel.id);
  if (track) previewPad({ ...track, knobs808: [...bassPanel.values] }, 36);
}

function flashBass(id) {
  if (!bassPanel.node?.isConnected || id !== bassPanel.id) return;
  const light = (led) => { bassPanel.led = led; drawBass([256, 88, 36, 40]); };
  light(1);
  clearTimeout(bassPanel.ledOff);
  bassPanel.ledOff = setTimeout(() => light(0), 220);
}

function buildBassPanel() {
  const node = element("div", null);
  node.id = "bass-panel";
  const canvas = element("canvas", null);
  canvas.width = 1440;
  canvas.height = 600;
  bassPanel.print = element("canvas", null);
  bassPanel.print.width = 1440;
  bassPanel.print.height = 600;
  bassPanel.renderer = createBassRenderer(canvas, bassPanel.print);
  node.classList.toggle("flat", !bassPanel.renderer);  // WebGL が無い時は、当たり判定を線で見せる

  const picture = svg("svg", { viewBox: "-360 -150 720 300", role: "group", "aria-label": "DR-808 BASS" });
  picture.append(...bassKnobs.map(bassKnob));
  const pad = svg("g", { class: "bass-pad", role: "button", tabindex: 0, "aria-label": "TEST" },
    svg("rect", { x: 275, y: -36, width: 42, height: 96, rx: 8 }));
  const push = (down) => { bassPanel.press = down; drawBass([262, -80, 70, 130]); };
  pad.addEventListener("pointerdown", () => { push(1); auditionBass(); });
  for (const type of ["pointerup", "pointerleave"]) pad.addEventListener(type, () => { if (bassPanel.press) push(0); });
  pad.addEventListener("keydown", (event) => {
    if (event.key !== "Enter" && event.key !== " ") return;
    event.preventDefault();
    event.stopPropagation();
    auditionBass();
  });
  const close = svg("g", { class: "bass-close", role: "button", tabindex: 0, "aria-label": "CLOSE" },
    svg("rect", { x: 296, y: -119, width: 26, height: 26, rx: 4 }));
  close.addEventListener("click", () => toggleBassPanel(false));
  picture.append(pad, close);
  node.append(canvas, picture);
  node.addEventListener("pointerdown", (event) => {  // 上の帯を持って動かせる
    if (event.target.closest(".bass-knob, .bass-pad, .bass-close")) return;
    const box = node.getBoundingClientRect();
    if (event.clientY - box.top > box.height * 0.25) return;
    const fromX = event.clientX - bassPanel.x, fromY = event.clientY - bassPanel.y;
    node.setPointerCapture(event.pointerId);
    const move = (e) => placeBassPanel(e.clientX - fromX, e.clientY - fromY);
    node.addEventListener("pointermove", move);
    node.addEventListener("lostpointercapture", () => node.removeEventListener("pointermove", move), { once: true });
  });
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
  if (!has || !bassPanel.open) return bassPanel.node?.remove();  // 作った物は取っておく(描画の準備は1回)
  const fresh = !bassPanel.node?.isConnected || bassPanel.id !== track.id;
  bassPanel.node ??= buildBassPanel();
  if (!bassPanel.node.isConnected) document.body.append(bassPanel.node);
  bassPanel.id = track.id;
  bassPanel.values = [...knobsOf(track)];
  bassKnobs.forEach((knob, index) => showKnob(index, false));
  if (fresh) bassPanel.lcd = null;
  showLcd(fresh ? "READY" : bassPanel.lcd);
  drawBass();
  placeBassPanel(bassPanel.x, bassPanel.y);
}

function toggleBassPanel(open = !bassPanel.open) {
  bassPanel.open = open;
  store("bassPanelOpen", open);
  syncBassPanel(rollTrack());
}

$("instrument-ui").addEventListener("click", () => toggleBassPanel());

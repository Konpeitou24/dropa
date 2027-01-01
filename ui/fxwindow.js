"use strict";

// エフェクトの画面。ミキサーの上に窓で開き、いくつでも並べられる
const effectWindows = new Map();  // effect id -> 窓
let windowTop = 10, windowsFor = null;

const gainOf = (value) => (value - 0.5) * 48;
const gainValue = (db) => Math.min(24, Math.max(-24, Math.round(db * 10) / 10)) / 48 + 0.5;
const decibel = (db) => `${db > 0.04 ? "+" : ""}${(Math.abs(db) < 0.05 ? 0 : db).toFixed(1)}`;
const effectSummary = (type, values) => (type === "gain" ? `${decibel(gainOf(values[0]))} dB` : "");

function svg(name, attributes) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", name);
  for (const [key, value] of Object.entries(attributes)) node.setAttribute(key, value);
  return node;
}

// ---- Gain: 大きなつまみと、数字で打てる表示 ----
const knobPoint = (value, radius) => {
  const angle = (-135 + value * 270) * Math.PI / 180;
  return [60 + Math.sin(angle) * radius, 62 - Math.cos(angle) * radius].map((n) => n.toFixed(2));
};
const arc = (from, to, radius) => {
  const [a, b] = from < to ? [from, to] : [to, from];
  return `M${knobPoint(a, radius)} A${radius} ${radius} 0 ${(b - a) * 270 > 180 ? 1 : 0} 1 ${knobPoint(b, radius)}`;
};

function buildGain(body, data, change) {
  const face = svg("svg", { viewBox: "0 0 120 108", class: "gain-knob", role: "slider", tabindex: "0", "aria-label": t("fx.gain") });
  const fill = svg("path", { class: "gain-fill" }), pointer = svg("line", { class: "gain-pointer" });
  face.append(svg("path", { class: "gain-rail", d: arc(0, 1, 42) }), fill);
  for (let db = -24; db <= 24; db += 6) {
    const major = db % 12 === 0;
    const [x1, y1] = knobPoint(gainValue(db), 47), [x2, y2] = knobPoint(gainValue(db), major ? 51 : 49);
    face.append(svg("line", { class: "gain-tick", x1, y1, x2, y2 }));
    if (!major) continue;
    const [x, y] = knobPoint(gainValue(db), 57);
    const text = svg("text", { x, y, class: db === 0 ? "gain-zero" : "" });
    text.textContent = db > 0 ? `+${db}` : String(db);
    face.append(text);
  }
  face.append(svg("circle", { class: "gain-cap", cx: 60, cy: 62, r: 32 }), pointer);
  const field = element("label", "gain-value");
  const input = element("input");
  input.type = "text";
  input.inputMode = "decimal";
  input.setAttribute("aria-label", t("fx.gain"));
  field.append(input, element("span", "", "dB"));
  body.append(face, field);
  const set = (db, commit) => change(0, gainValue(db), commit);
  const now = () => gainOf(data().values[0]);
  face.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.preventDefault();
    const start = now();
    let fine = false;
    face.classList.add("held");
    // 上下に引く。Shift で細かく
    drag(face, event, (dx, dy, e) => { fine = e.shiftKey; set(start + (dx - dy) * (fine ? 0.05 : 0.25), false); }, (moved) => {
      face.classList.remove("held");
      if (moved) set(now(), true);
    });
  });
  face.addEventListener("dblclick", () => set(0, true));
  let timer = 0;
  const nudge = (step) => {
    set(now() + step, false);
    clearTimeout(timer);
    timer = setTimeout(() => set(now(), true), 300);
  };
  face.addEventListener("wheel", (event) => { event.preventDefault(); nudge(-Math.sign(event.deltaY) * (event.shiftKey ? 0.1 : 0.5)); }, { passive: false });
  face.addEventListener("keydown", (event) => {
    const step = { ArrowUp: 0.5, ArrowRight: 0.5, ArrowDown: -0.5, ArrowLeft: -0.5 }[event.key];
    if (!step) return;
    event.preventDefault();
    event.stopPropagation();
    nudge(step);
  });
  input.addEventListener("focus", () => input.select());
  input.addEventListener("keydown", (event) => {
    event.stopPropagation();  // 打っている間は、再生などのキーにしない
    if (event.key === "Enter") input.blur();
    if (event.key === "Escape") { input.value = decibel(now()); input.blur(); }
  });
  input.addEventListener("change", () => {
    const db = Number.parseFloat(input.value.replace(/[−ー－]/g, "-"));
    if (Number.isFinite(db)) set(db, true);
    else input.value = decibel(now());
  });
  return () => {
    const value = data().values[0];
    fill.setAttribute("d", Math.abs(value - 0.5) < 0.001 ? "" : arc(0.5, value, 42));
    const [x1, y1] = knobPoint(value, 14), [x2, y2] = knobPoint(value, 29);
    for (const [key, v] of Object.entries({ x1, y1, x2, y2 })) pointer.setAttribute(key, v);
    face.setAttribute("aria-valuetext", `${decibel(gainOf(value))} dB`);
    if (document.activeElement !== input) input.value = decibel(gainOf(value));
  };
}

const effectScreens = { gain: buildGain };

// ---- 窓 ----
function raiseWindow(view) {
  if (view.node.style.zIndex !== String(windowTop)) view.node.style.zIndex = ++windowTop;
}

// ミキサーからはみ出さない位置にする
function placeWindow(view, x, y) {
  const area = $("mixer");
  view.x = Math.max(0, Math.min(x, area.clientWidth - view.node.offsetWidth));
  view.y = Math.max(0, Math.min(y, area.clientHeight - view.node.offsetHeight));
  view.node.style.translate = `${view.x}px ${view.y}px`;
}

function createEffectWindow(target, effect) {
  const node = element("section", "fx-window");
  const view = { node, target, id: effect.id, data: { ...effect, values: [...effect.values] }, x: 0, y: 0 };
  const push = (commit) => {
    showEffectWindow(view);
    const row = effectRows.get(view.id);
    if (row) { row.data = { ...view.data, values: [...view.data.values] }; showEffectRow(row); }
    sendEffect(target, view.data, commit);
  };
  const head = element("header");
  view.title = element("span");
  view.power = effectButton("power", "power", t("fx.power"), () => { view.data.on = !view.data.on; push(true); });
  head.append(view.power, view.title, effectButton("close", "cross", t("fx.close"), () => toggleEffectWindow(target, view.id)));
  const body = element("div", "fx-body");
  node.append(head, body);
  view.show = effectScreens[effect.type](body, () => view.data, (index, value, commit) => { view.data.values[index] = value; push(commit); });
  node.addEventListener("pointerdown", () => raiseWindow(view), true);
  head.addEventListener("pointerdown", (event) => {
    if (event.button !== 0 || event.target.closest("button")) return;
    event.preventDefault();
    const { x, y } = view;
    drag(head, event, (dx, dy) => placeWindow(view, x + dx, y + dy), () => {});
  });
  return view;
}

function showEffectWindow(view) {
  view.node.classList.toggle("off", !view.data.on);
  view.power.setAttribute("aria-pressed", String(view.data.on));
  view.title.textContent = `${t(`fx.${view.data.type}`)} ・ ${targetName(view.target)}`;
  view.show();
}

function toggleEffectWindow(target, id) {
  const open = effectWindows.get(id);
  if (open) {
    open.node.remove();
    effectWindows.delete(id);
  } else {
    const effect = effectList(target)?.find((e) => e.id === id);
    if (!effect) return;
    const view = createEffectWindow(target, effect);
    effectWindows.set(id, view);
    $("mixer").append(view.node);
    showEffectWindow(view);
    raiseWindow(view);
    // 左から順に並べて、入らなくなったら少しずらして重ねる
    const width = view.node.offsetWidth + 8, fit = Math.max(1, Math.floor($("mixer").clientWidth / width));
    const at = effectWindows.size - 1;
    placeWindow(view, 8 + (at % fit) * width, 24 + Math.floor(at / fit) * 32);
  }
  const row = effectRows.get(id);
  if (row) showEffectRow(row);
}

// 曲の中身に合わせる。外されたエフェクトの窓と、別の曲になった時の窓は閉じる
function renderEffectWindows() {
  if (!project) return;
  const other = windowsFor !== project.name;
  windowsFor = project.name;
  for (const [id, view] of effectWindows) {
    const effect = !other && effectList(view.target)?.find((e) => e.id === id);
    if (!effect) {
      view.node.remove();
      effectWindows.delete(id);
      continue;
    }
    view.data = { ...effect, values: [...effect.values] };
    showEffectWindow(view);
  }
}

new ResizeObserver(() => { for (const view of effectWindows.values()) placeWindow(view, view.x, view.y); }).observe($("mixer"));

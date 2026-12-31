"use strict";

// エフェクトのペイン。ミキサーの列の FX で開き、右に並ぶ。上から順にかかる
const kEffectTypes = ["eq", "comp", "delay", "reverb"];
const kDelaySteps = ["1/16", "1/8", "1/8.", "1/4", "1/4.", "1/2"];
const effectDefaults = { eq: [0.5, 0.5, 0.5, 0.5], comp: [0.65, 0.4, 0.3, 0.2], delay: [0.6, 0.35, 0.25, 1], reverb: [0.55, 0.5, 0.25, 1] };
const percent = (v) => `${Math.round(v * 100)}%`;
const boost = (v) => `${v > 0.5 ? "+" : ""}${((v - 0.5) * 30).toFixed(1)}`;
const hertz = (v) => { const hz = 200 * 40 ** v; return hz < 1000 ? `${Math.round(hz)} Hz` : `${(hz / 1000).toFixed(1)} kHz`; };
// つまみ: [名前, 表示]。4つめが切り替えのものは switch に書く
const effectKnobs = {
  eq: { knobs: [["low", boost], ["mid", boost], ["high", boost], ["freq", hertz]] },
  comp: { knobs: [["threshold", (v) => `${Math.round(v * 48 - 48)} dB`], ["ratio", (v) => `${(1 + v * v * 19).toFixed(1)}:1`],
    ["speed", percent], ["gain", (v) => `+${(v * 24).toFixed(1)}`]] },
  delay: { knobs: [["time", (v) => kDelaySteps[Math.round(v * 5)]], ["repeat", percent], ["mix", percent]], switch: ["mono", "bounce"] },
  reverb: { knobs: [["size", percent], ["damp", percent], ["mix", percent]], switch: ["mono", "stereo"] },
};

let effectTarget = null;  // 開いている列(トラックの ID、0 は全体)
const effectCards = new Map();  // effect id -> 部品

const effectList = (target) => (target === 0 ? project.inserts : project.tracks.find((t) => t.id === target)?.inserts);

function openEffects(target) {
  effectTarget = effectTarget === target ? null : target;
  renderMixer();
}

// ---- 効き方の絵。値が変わるたびに描き直す ----
function effectPath(type, [a, b, c, d]) {
  const line = (points) => `M${points.map(([x, y]) => `${x.toFixed(1)} ${y.toFixed(1)}`).join(" L")}`;
  const steps = Array.from({ length: 61 }, (_, i) => i / 60);
  if (type === "eq") {
    const centre = Math.log10(200 * 40 ** d);
    return line(steps.map((x) => {
      const f = Math.log10(30) + x * Math.log10(16000 / 30);
      const low = (a - 0.5) / (1 + 10 ** ((f - Math.log10(120)) * 4)), high = (c - 0.5) / (1 + 10 ** ((Math.log10(6000) - f) * 4));
      const mid = (b - 0.5) * Math.exp(-(((f - centre) / 0.28) ** 2));
      return [x * 100, 20 - (low + mid + high) * 34];
    }));
  }
  if (type === "comp") {
    const threshold = a * 48 - 48, ratio = 1 + b * b * 19;
    return line(steps.map((x) => {
      const input = x * 48 - 48, out = input > threshold ? threshold + (input - threshold) / ratio : input;
      return [x * 100, Math.max(2, 38 - ((out + d * 24 + 48) / 60) * 36)];
    }));
  }
  if (type === "delay") {
    let path = "", level = 1;
    const gap = 7 + a * 18;
    for (let x = 4, n = 0; x < 98 && level > 0.06; x += gap, n++) {
      const height = level * (n ? 8 + c * 26 : 34), bounce = d >= 0.5 && n;
      const y = bounce ? (n % 2 ? 20 - height / 2 - 4 : 20 + height / 2 + 4) : 20;
      path += `M${x.toFixed(1)} ${(y - height / 2).toFixed(1)} v${height.toFixed(1)}`;
      if (n) level *= b * 0.9;
    }
    return path;
  }
  const length = 0.12 + a * 0.6;
  const top = steps.map((x) => [x * 100, 20 - 17 * Math.exp(-x / length) * (0.35 + c * 0.65) * (1 - b * 0.35 * Math.min(1, x * 3))]);
  return `${line(top)} L${[...top].reverse().map(([x, y]) => `${x.toFixed(1)} ${(40 - y).toFixed(1)}`).join(" L")}Z`;
}

function effectButton(className, iconName, label, onClick) {
  const button = element("button", className);
  button.type = "button";
  button.title = label;
  button.setAttribute("aria-label", label);
  button.append(icon(iconName));
  button.addEventListener("click", onClick);
  return button;
}

function createEffectCard(effect, target) {
  const { type, id } = effect, spec = effectKnobs[type];
  const node = element("article", `effect effect-${type}`);
  const head = element("header");
  const card = { node, target, data: { ...effect, values: [...effect.values] }, sliders: [] };
  const push = (commit) => {
    send({ type: "setEffect", target, id, on: card.data.on, values: card.data.values, commit });
    showEffectCard(card);
  };
  const change = (index, value, commit) => { card.data.values[index] = value; push(commit); };
  const power = effectButton("power", "power", t("fx.power"), () => { card.data.on = !card.data.on; push(true); });
  head.append(icon(type), element("span", "", t(`fx.${type}`)), power,
    effectButton("remove", "cross", t("fx.remove"), () => send({ type: "removeEffect", target, id })));
  head.addEventListener("pointerdown", (event) => dragEffect(card, id, event));
  const graph = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  graph.setAttribute("viewBox", "0 0 100 40");
  graph.setAttribute("preserveAspectRatio", "none");
  graph.setAttribute("class", "effect-graph");
  card.path = document.createElementNS("http://www.w3.org/2000/svg", "path");
  graph.append(card.path);
  node.append(head, graph);
  spec.knobs.forEach(([key, format], index) => {
    const steps = type === "delay" && index === 0 ? 5 : 0;
    const snap = (v) => (steps ? Math.round(v * steps) / steps : v);
    const row = element("div", "effect-knob");
    const text = element("output");
    const control = slider("pan param", t(`fx.${key}`), {
      vertical: false, reset: effectDefaults[type][index],
      onInput: (v) => change(index, snap(v), false),
      onCommit: (v) => change(index, snap(v), true),
    });
    row.append(element("span", "", t(`fx.${key}`)), control.node, text);
    node.append(row);
    card.sliders.push({ control, text, format, index });
  });
  if (spec.switch) {
    const group = element("div", "effect-switch");
    card.choices = spec.switch.map((name, value) => {
      const button = effectButton("", name, t(`fx.${name}`), () => change(3, value, true));
      group.append(button);
      return button;
    });
    node.append(group);
  }
  return card;
}

function showEffectCard(card) {
  const { values, on, type } = card.data;
  card.node.classList.toggle("off", !on);
  card.node.querySelector(".power").setAttribute("aria-pressed", String(on));
  card.path.setAttribute("d", effectPath(type, values));
  for (const { control, text, format, index } of card.sliders) {
    control.show(values[index]);
    text.textContent = format(values[index]);
  }
  card.choices?.forEach((button, value) => button.setAttribute("aria-pressed", String((values[3] >= 0.5) === (value === 1))));
}

// 見出しを引いて、かける順を入れ替える
function dragEffect(card, id, event) {
  if (event.button !== 0 || event.target.closest("button")) return;
  event.preventDefault();
  const cards = [...$("effect-list").children];
  const from = cards.indexOf(card.node);
  const middles = cards.map((node) => node.offsetTop + node.offsetHeight / 2);
  let to = from;
  card.node.classList.add("carried");
  drag(event.currentTarget, event, (dx, dy) => {
    card.node.style.translate = `0 ${dy}px`;
    const at = middles[from] + dy;
    to = middles.filter((middle, i) => i !== from && middle < at).length;
    cards.forEach((node, i) => {
      if (node === card.node) return;
      const shift = i > from && i <= to ? -1 : i < from && i >= to ? 1 : 0;
      node.style.translate = shift ? `0 ${shift * (card.node.offsetHeight + 6)}px` : "";
    });
  }, () => {
    for (const node of cards) node.style.translate = "";
    card.node.classList.remove("carried");
    if (to === from) return;
    $("effect-list").insertBefore(card.node, to > from ? cards[to].nextSibling : cards[to]);
    send({ type: "moveEffect", target: card.target, id, to });
  });
}

function renderEffects() {
  const list = project && effectTarget !== null ? effectList(effectTarget) : undefined;
  if (!list) effectTarget = null;
  $("effects").hidden = !list;
  for (const strip of strips.values()) showEffectMark(strip.fx, strip.id);
  showEffectMark(masterStrip.fx, 0);
  if (!list) return effectCards.clear(), $("effect-list").replaceChildren();
  const track = project.tracks.find((t_) => t_.id === effectTarget);
  $("effects-name").textContent = track ? trackName(track) : t("mixer.master");
  const alive = new Set(list.map((e) => e.id));
  for (const [id, card] of effectCards) {
    if (alive.has(id) && card.target === effectTarget) continue;
    effectCards.delete(id);
    card.node.remove();
  }
  list.forEach((effect, i) => {
    let card = effectCards.get(effect.id);
    if (!card) {
      card = createEffectCard(effect, effectTarget);
      effectCards.set(effect.id, card);
    }
    card.data = { ...effect, values: [...effect.values] };
    if ($("effect-list").children[i] !== card.node) $("effect-list").insertBefore(card.node, $("effect-list").children[i] ?? null);
    showEffectCard(card);
  });
  for (const button of $("effect-add").children) button.disabled = list.length >= 8;
}

function showEffectMark(button, target) {
  if (!button) return;
  const count = project && effectList(target)?.filter((e) => e.on).length;
  button.dataset.count = count || "";
  button.setAttribute("aria-pressed", String(effectTarget === target));
}

const effectFxButton = (target) => effectButton("toggle fx", "fx", t("fx.open"), () => openEffects(target));

function buildEffects() {
  const shapes = {
    fx: '<path d="M3 6h9M3 6v12M3 12h6M13 10l8 8M21 10l-8 8"/>',
    eq: '<path d="M5 3v18M12 3v18M19 3v18"/><path d="M2.5 15h5M9.5 8h5M16.5 13h5"/>',
    comp: '<path d="M3 12h18M12 2v6M9 5.500l3 3 3-3M12 22v-6M9 18.500l3-3 3 3"/>',
    delay: '<path d="M4 4v16M10 7v10M15.500 9.500v5M20.500 11v2"/>',
    reverb: '<circle cx="5" cy="12" r="1.800"/><path d="M9.500 8a6 6 0 0 1 0 8M13.500 5a10.500 10.500 0 0 1 0 14M17.500 2.500a14.500 14.500 0 0 1 0 19"/>',
    power: '<path d="M12 3v9M7 6a8.500 8.500 0 1 0 10 0"/>',
    mono: '<circle cx="12" cy="12" r="7"/>',
    stereo: '<circle cx="9" cy="12" r="6"/><circle cx="15" cy="12" r="6"/>',
    bounce: '<circle cx="4" cy="12" r="2"/><circle cx="20" cy="12" r="2"/><path d="M6 10q6-9 12 0M18 14q-6 9-12 0"/>',
  };
  const sprite = document.createElement("div");
  sprite.innerHTML = `<svg xmlns="http://www.w3.org/2000/svg" hidden>${Object.entries(shapes).map(([name, shape]) =>
    `<symbol id="i-${name}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">${shape}</symbol>`).join("")}</svg>`;
  document.body.append(sprite.firstChild);
  const pane = element("aside");
  pane.id = "effects";
  pane.hidden = true;
  const head = element("header");
  const name = element("span");
  name.id = "effects-name";
  head.append(icon("fx"), name, effectButton("close", "cross", t("fx.close"), () => openEffects(effectTarget)));
  const list = element("div");
  list.id = "effect-list";
  const add = element("div");
  add.id = "effect-add";
  for (const type of kEffectTypes) {
    const button = effectButton("", type, t(`fx.${type}`), () => send({ type: "addEffect", target: effectTarget, effect: type }));
    button.dataset.type = type;
    button.append(element("small", "", t(`fx.${type}`)));
    add.append(button);
  }
  pane.append(head, list, add);
  $("mixer").append(pane);
  masterStrip.fx = effectFxButton(0);
  const toggles = element("div", "toggles");
  toggles.append(masterStrip.fx);
  $("master").insertBefore(toggles, $("master").children[1]);
}
buildEffects();

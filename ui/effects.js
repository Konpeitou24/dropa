"use strict";

// エフェクトの一覧のペイン。ミキサーの列の FX で開く。上から順にかかる。
// ここに並ぶのは名前だけで、押すと画面が窓で開く(fxwindow.js)
const kEffectTypes = ["gain"];
const effectDefaults = { gain: [0.5, 0, 0, 0] };
const percent = (v) => `${Math.round(v * 100)}%`;

let effectTarget = null;  // 開いている列(トラックの ID、0 は全体)
const effectRows = new Map();  // effect id -> 行

// target はトラックの ID(0 は全体、負は送り先)
const sendOf = (target) => (target < 0 ? (project.sends ?? []).find((s) => s.id === -target) : undefined);
const effectList = (target) => (target === 0 ? project.inserts : target < 0 ? sendOf(target)?.inserts
  : project.tracks.find((t) => t.id === target)?.inserts);
// 送り先は、並びの順に A, B, C, D と呼ぶ
const sendLetter = (id) => "ABCD"[project.sends.findIndex((s) => s.id === id)];
function targetName(target) {
  const track = project.tracks.find((t_) => t_.id === target);
  return track ? trackName(track) : target < 0 ? t("fx.send", sendLetter(-target)) : t("mixer.master");
}

function openEffects(target) {
  effectTarget = effectTarget === target ? null : target;
  renderMixer();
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

const sendEffect = (target, data, commit) =>
  send({ type: "setEffect", target, id: data.id, on: data.on, values: data.values, commit });

function createEffectRow(effect, target) {
  const { type, id } = effect;
  const node = element("article", "effect");
  const row = { node, target, data: effect };
  const power = effectButton("power", "power", t("fx.power"), () => {
    row.data.on = !row.data.on;
    showEffectRow(row);
    sendEffect(target, row.data, true);
  });
  const open = element("button", "effect-open");
  open.type = "button";
  row.value = element("output");
  open.append(icon(type), element("span", "", type === "vst3" ? effect.name : t(`fx.${type}`)), row.value);
  node.append(power, open, effectButton("remove", "cross", t("fx.remove"), () => send({ type: "removeEffect", target, id })));
  // 引けば順の入れ替え、押しただけなら画面を開く
  let carried = false;
  open.addEventListener("pointerdown", (event) => { carried = false; dragEffect(row, id, event, () => { carried = true; }); });
  open.addEventListener("click", () => {
    if (carried) return;
    if (type === "vst3") send({ type: "openEffect", id });  // 画面はプラグインのもの
    else toggleEffectWindow(target, id);
  });
  return row;
}

function showEffectRow(row) {
  const { on, type, values, id } = row.data;
  row.node.classList.toggle("off", !on);
  row.node.classList.toggle("missing", !!row.data.missing);
  row.node.querySelector(".power").setAttribute("aria-pressed", String(on));
  row.node.querySelector(".effect-open").setAttribute("aria-pressed", String(effectWindows.has(id)));
  row.value.textContent = effectSummary(type, values);
}

function dragEffect(row, id, event, onCarry) {
  if (event.button !== 0) return;
  const rows = [...$("effect-list").children];
  const from = rows.indexOf(row.node);
  const middles = rows.map((node) => node.offsetTop + node.offsetHeight / 2);
  let to = from;
  drag(event.currentTarget, event, (dx, dy) => {
    onCarry();
    row.node.classList.add("carried");
    row.node.style.translate = `0 ${dy}px`;
    const at = middles[from] + dy;
    to = middles.filter((middle, i) => i !== from && middle < at).length;
    rows.forEach((node, i) => {
      if (node === row.node) return;
      const shift = i > from && i <= to ? -1 : i < from && i >= to ? 1 : 0;
      node.style.translate = shift ? `0 ${shift * (row.node.offsetHeight + 4)}px` : "";
    });
  }, () => {
    for (const node of rows) node.style.translate = "";
    row.node.classList.remove("carried");
    if (to === from) return;
    $("effect-list").insertBefore(row.node, to > from ? rows[to].nextSibling : rows[to]);
    send({ type: "moveEffect", target: row.target, id, to });
  });
}

// ---- センド ----
let sendRows = "";  // いま並べているもの(同じなら作り直さず、値だけ合わせる)
let sendControls = [];

function sendSlider(label, reset, toValue, message, show) {
  const text = element("output");
  const send_ = (v, commit) => {
    text.textContent = show(v);
    send({ type: "setSend", ...message(toValue(v)), commit });
  };
  const control = slider("pan param", label, { vertical: false, reset, onInput: (v) => send_(v, false), onCommit: (v) => send_(v, true) });
  return { control, text, set: (v) => { control.show(v); text.textContent = show(v); } };
}

// トラックを開いている時は送る量、送り先を開いている時は戻りの大きさ
function renderSends() {
  const track = project.tracks.find((t_) => t_.id === effectTarget);
  const bus = sendOf(effectTarget), sends = project.sends ?? [];
  const box = $("effect-sends");
  box.hidden = !track && !bus;
  const shape = `${effectTarget}:${sends.map((s) => s.id)}`;
  if (shape !== sendRows) {
    sendRows = shape;
    sendControls = [];
    box.replaceChildren();
    if (track) {
      for (const s of sends) {
        const row = element("div", "effect-knob");
        const open = element("button", "send-name", sendLetter(s.id));
        open.type = "button";
        open.title = t("fx.send", sendLetter(s.id));
        open.addEventListener("click", () => openEffects(-s.id));
        const line = sendSlider(t("fx.send", sendLetter(s.id)), 0, (v) => v, (amount) => ({ track: track.id, id: s.id, amount }), percent);
        row.append(open, line.control.node, line.text);
        box.append(row);
        sendControls.push({ ...line, value: (p) => p.tracks.find((t_) => t_.id === track.id).sends?.[s.id] ?? 0 });
      }
      if (sends.length < 4) {
        box.append(effectButton("send-add", "plus", t("fx.addSend"), () => send({ type: "addSend", effect: "", track: track.id })));
        box.lastChild.append(element("small", "", t("fx.addSend")));
      }
    } else if (bus) {
      const row = element("div", "effect-knob");
      const line = sendSlider(t("fx.return"), fromGain(1), toGain, (level) => ({ id: bus.id, level }), (v) => gainText(toGain(v)));
      row.append(element("span", "", t("fx.return")), line.control.node, line.text);
      box.append(row, effectButton("send-remove", "trash", t("fx.removeSend"), () => send({ type: "removeSend", id: bus.id })));
      sendControls.push({ ...line, value: () => fromGain(sendOf(effectTarget).level) });
    }
  }
  for (const line of sendControls) line.set(line.value(project));
}

// マスターの列に、送り先を開くボタンを並べる
function renderSendButtons() {
  const sends = project?.sends ?? [];
  $("send-open").replaceChildren(...sends.map((s) => {
    const button = element("button", "toggle", sendLetter(s.id));
    button.type = "button";
    button.title = t("fx.send", sendLetter(s.id));
    button.setAttribute("aria-pressed", String(effectTarget === -s.id));
    button.addEventListener("click", () => openEffects(-s.id));
    return button;
  }));
}

function renderEffects() {
  const list = project && effectTarget !== null ? effectList(effectTarget) : undefined;
  if (!list) effectTarget = null;
  $("effects").hidden = !list;
  for (const strip of strips.values()) showEffectMark(strip.fx, strip.id);
  showEffectMark(masterStrip.fx, 0);
  renderSendButtons();
  renderEffectWindows();
  if (!list) return effectRows.clear(), (sendRows = ""), $("effect-list").replaceChildren();
  renderSends();
  $("effects-name").textContent = targetName(effectTarget);
  const alive = new Set(list.map((e) => e.id));
  for (const [id, row] of effectRows) {
    if (alive.has(id) && row.target === effectTarget) continue;
    effectRows.delete(id);
    row.node.remove();
  }
  list.forEach((effect, i) => {
    let row = effectRows.get(effect.id);
    if (!row) {
      row = createEffectRow(effect, effectTarget);
      effectRows.set(effect.id, row);
    }
    row.data = { ...effect, values: [...effect.values] };
    if ($("effect-list").children[i] !== row.node) $("effect-list").insertBefore(row.node, $("effect-list").children[i] ?? null);
    showEffectRow(row);
  });
  for (const button of $("effect-add").children) button.disabled = list.length >= 8;
  renderEffectPlugins(list.length >= 8);
}

// ---- VST3 を差す。一覧はペインの中に開く ----
let choosing = false;

function renderEffectPlugins(full) {
  const box = $("effect-plugins");
  box.hidden = !choosing || full;
  $("effect-vst3").setAttribute("aria-expanded", String(!box.hidden));
  if (box.hidden) return box.replaceChildren();
  const found = (pluginScan?.effects ?? []).filter((p) => !pluginHidden.has(p.path))
    .sort((a, b) => pluginFavorites.has(b.path) - pluginFavorites.has(a.path) || a.name.localeCompare(b.name));
  box.classList.toggle("scanning", !pluginScan || !!pluginScan.scanning);
  box.replaceChildren(...found.map((p) => {
    const button = element("button");
    button.type = "button";
    button.title = p.vendor;
    button.append(element("span", "", p.name), element("small", "", p.vendor));
    button.addEventListener("click", () => {
      choosing = false;
      send({ type: "addEffect", target: effectTarget, effect: "vst3", path: p.path, classId: p.classId, name: p.name });
      renderEffects();
    });
    return button;
  }));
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
    vst3: '<path d="M8 3v5M16 3v5M6 8h12v3a6 6 0 0 1-12 0zM12 17v4"/>',
    gain: '<circle cx="12" cy="13" r="7"/><path d="M12 13l3.500-3.500M3.500 4.500h5M6 2v5M15.500 4.500h5"/>',
    power: '<path d="M12 3v9M7 6a8.500 8.500 0 1 0 10 0"/>',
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
    const button = effectButton("", "plus", t(`fx.${type}`), () => send({ type: "addEffect", target: effectTarget, effect: type }));
    button.dataset.type = type;
    button.append(element("small", "", t(`fx.${type}`)));
    add.append(button);
  }
  const vst3 = effectButton("", "vst3", t("fx.vst3"), () => {
    choosing = !choosing;
    if (choosing && !pluginScan) send({ type: "scanPlugins", folders: pluginFolders });
    renderEffects();
  });
  vst3.id = "effect-vst3";
  vst3.append(element("small", "", t("fx.vst3")));
  add.append(vst3);
  const plugins = element("div");
  plugins.id = "effect-plugins";
  plugins.hidden = true;
  const sends = element("div");
  sends.id = "effect-sends";
  pane.append(head, list, add, plugins, sends);
  $("mixer").append(pane);
  masterStrip.fx = effectFxButton(0);
  const toggles = element("div", "toggles");
  const sendOpen = element("span");
  sendOpen.id = "send-open";
  toggles.append(masterStrip.fx, sendOpen);
  $("master").insertBefore(toggles, $("master").children[1]);
}
buildEffects();

"use strict";

// FX のペインで VST3 を選ぶ一覧。お気に入りとカテゴリに分け、探して並べ替える。
// カテゴリは見出しを引けば順が入れ替わり、押せば畳める
let choosing = false;
let fxSort = load("fxSort", { by: "name", desc: false });
let fxOrder = load("fxOrder", []);
let fxClosed = new Set(load("fxClosed", []));
let fxQuery = "";

const FX_STARRED = "*";
const FX_OTHER = "";
const FX_OWN = "Dropa";

// VST3 の分類は "Fx|Dynamics" の形。最初の意味のある語をカテゴリにする。
// Dropa のエフェクトはこの一覧でだけまとめる。プラグインの分類は変えないので、ほかの DAW では EQ などのまま
const fxCategory = (p) => p.vendor === "Konpeitou" && p.name.startsWith("Dropa ") ? FX_OWN : (p.category ?? "").split("|")
  .find((part) => part && !["Fx", "Instrument", "Mono", "Stereo", "Surround", "OnlyRT", "OnlyOfflineProcess", "External"].includes(part)) ?? FX_OTHER;

function fxGroups(found) {
  const query = fxQuery.trim().toLowerCase();
  const compare = (a, b) => (fxSort.by === "vendor" ? (a.vendor ?? "").localeCompare(b.vendor ?? "") : 0) || a.name.localeCompare(b.name);
  const groups = new Map();
  for (const p of found.filter((p_) => `${p_.name} ${p_.vendor ?? ""}`.toLowerCase().includes(query))
    .sort((a, b) => (fxSort.desc ? compare(b, a) : compare(a, b)))) {
    const key = pluginFavorites.has(p.path) ? FX_STARRED : fxCategory(p);
    if (!groups.has(key)) groups.set(key, []);
    groups.get(key).push(p);
  }
  // お気に入りは一番上。ほかは並べ替えた順、まだ動かしていないものは名前順で「その他」が最後
  const rank = (key) => (key === FX_STARRED ? -1 : fxOrder.includes(key) ? fxOrder.indexOf(key) : fxOrder.length + (key === FX_OTHER ? 1 : 0));
  return [...groups].sort(([a], [b]) => rank(a) - rank(b) || a.localeCompare(b));
}

function fxPluginRow(p) {
  const row = element("div", "fx-row");
  const pick = element("button", "fx-pick");
  pick.type = "button";
  pick.title = p.vendor;
  pick.append(element("span", "", p.name), element("small", "", p.vendor));
  pick.addEventListener("click", () => {
    choosing = false;
    send({ type: "addEffect", target: effectTarget, effect: "vst3", path: p.path, classId: p.classId, name: p.name });
    renderEffects();
  });
  const starred = pluginFavorites.has(p.path);
  const star = effectButton("fx-star", "star", t("plugins.star"), () => {
    toggleMark(pluginFavorites, "pluginFavorites", p.path);
    renderEffects();
  });
  star.setAttribute("aria-pressed", String(starred));
  row.append(pick, star);
  return row;
}

function fxGroup([key, plugins]) {
  const group = element("section", "fx-group");
  group.dataset.key = key;
  const closed = fxClosed.has(key) && !fxQuery.trim();
  group.classList.toggle("closed", closed);
  const head = element("button", "fx-head");
  head.type = "button";
  head.setAttribute("aria-expanded", String(!closed));
  const name = key === FX_STARRED ? t("fx.starred") : key === FX_OTHER ? t("fx.other") : key;
  head.append(icon("fold"), element("span", "", name), element("small", "", String(plugins.length)));
  let carried = false;
  if (key !== FX_STARRED) {
    head.classList.add("movable");
    head.addEventListener("pointerdown", (event) => { carried = false; dragFxGroup(group, event, () => { carried = true; }); });
  }
  head.addEventListener("click", () => {
    if (carried) return;
    if (!fxClosed.delete(key)) fxClosed.add(key);
    store("fxClosed", [...fxClosed]);
    renderEffects();
  });
  group.append(head, ...(closed ? [] : plugins.map(fxPluginRow)));
  return group;
}

function dragFxGroup(group, event, onCarry) {
  if (event.button !== 0) return;
  const head = event.currentTarget, scroll = group.parentNode, startY = event.clientY;
  const groups = [...scroll.children].filter((node) => node.dataset.key !== FX_STARRED);
  const from = groups.indexOf(group);
  const middles = groups.map((node) => node.offsetTop + node.offsetHeight / 2);
  const height = group.offsetHeight + 4;
  let to = from, moved = false;
  drag(head, event, (dx, dy) => {
    // 手ぶれは押しただけとして扱う
    if (!moved && Math.abs(event.clientY + dy - startY) < 4) return;
    moved = true;
    onCarry();
    group.classList.add("carried");
    group.style.translate = `0 ${dy}px`;
    const at = group.offsetTop + dy + head.offsetHeight / 2;
    to = middles.filter((middle, i) => i !== from && middle < at).length;
    groups.forEach((node, i) => {
      if (node === group) return;
      const shift = i > from && i <= to ? -1 : i < from && i >= to ? 1 : 0;
      node.style.translate = shift ? `0 ${shift * height}px` : "";
    });
  }, () => {
    for (const node of groups) node.style.translate = "";
    group.classList.remove("carried");
    if (to === from) return;
    const keys = groups.map((node) => node.dataset.key);
    keys.splice(to, 0, keys.splice(from, 1)[0]);
    // いま出ていないカテゴリの順は残す
    store("fxOrder", fxOrder = [...keys, ...fxOrder.filter((key) => !keys.includes(key))]);
    renderEffects();
  });
}

// 探す欄と並べ替えは一度だけ作り、打っている間に作り直さない
function buildFxTools(box) {
  const tools = element("div", "fx-tools");
  const search = element("input");
  search.type = "search";
  search.id = "fx-search";
  search.spellcheck = false;
  search.placeholder = t("fx.search");
  search.setAttribute("aria-label", t("fx.search"));
  search.addEventListener("input", () => { fxQuery = search.value; renderEffects(); });
  const resort = (change) => { store("fxSort", fxSort = { ...fxSort, ...change }); renderEffects(); };
  const by = element("button", "fx-by");
  by.type = "button";
  by.addEventListener("click", () => resort({ by: fxSort.by === "name" ? "vendor" : "name" }));
  const way = effectButton("fx-way", "sort-up", t("fx.asc"), () => resort({ desc: !fxSort.desc }));
  tools.append(search, by, way);
  box.append(tools, element("div", "fx-scroll"));
}

function renderEffectPlugins(full) {
  const box = $("effect-plugins");
  box.hidden = !choosing || full;
  $("effects").classList.toggle("picking", !box.hidden);
  $("effect-vst3").setAttribute("aria-expanded", String(!box.hidden));
  if (box.hidden) return box.replaceChildren(), (fxQuery = "");
  if (!box.firstChild) buildFxTools(box);
  const [, by, way] = box.firstChild.children;
  by.textContent = t(fxSort.by === "name" ? "fx.byName" : "fx.byVendor");
  way.title = t(fxSort.desc ? "fx.desc" : "fx.asc");
  way.setAttribute("aria-label", way.title);
  way.replaceChildren(icon(fxSort.desc ? "sort-down" : "sort-up"));
  const found = (pluginScan?.effects ?? []).filter((p) => !pluginHidden.has(p.path));
  const groups = fxGroups(found);
  const scroll = box.lastChild;
  scroll.classList.toggle("scanning", !pluginScan || !!pluginScan.scanning);
  const top = scroll.scrollTop;
  scroll.replaceChildren(...groups.map(fxGroup));
  if (!groups.length && found.length) scroll.append(element("p", "", t("plugins.noMatch")));
  scroll.scrollTop = top;
}

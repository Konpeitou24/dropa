"use strict";

// 画面は「命令を送る」「届いた状態を描く」だけ。曲のデータは C++ 側が持つ。
const host = window.chrome?.webview;
const send = (message) => host?.postMessage(typeof message === "string" ? message : JSON.stringify(message));
const $ = (id) => document.getElementById(id);

// 文言はキーで引く。見つからないキーはそのまま出して気づけるようにする
function t(key, ...values) {
  const text = window.LANG[key] ?? key;
  return text.replace(/\{(\d+)\}/g, (_, i) => values[i]);
}

function applyLanguage() {
  for (const node of document.querySelectorAll("[data-i18n]")) node.textContent = t(node.dataset.i18n);
  for (const node of document.querySelectorAll("[data-i18n-title]")) node.title = t(node.dataset.i18nTitle);
  for (const node of document.querySelectorAll("[data-i18n-placeholder]")) node.placeholder = t(node.dataset.i18nPlaceholder);
  for (const node of document.querySelectorAll("[data-i18n-label]")) node.setAttribute("aria-label", t(node.dataset.i18nLabel));
}

let project = null;
let folder = null;
let places = [];
let knownIds = new Set();

// ---- 小さな道具 ----
function element(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

function icon(name) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  const use = document.createElementNS("http://www.w3.org/2000/svg", "use");
  use.setAttribute("href", `#i-${name}`);
  svg.append(use);
  return svg;
}

function appIcon() {
  const image = element("img", "app-icon");
  image.src = "icon.svg";
  image.alt = "";
  return image;
}

function row(iconName, label, onClick, className = "") {
  const button = element("button", `row ${className}`);
  button.type = "button";
  button.title = label;
  // Dropa のアイコンはグラデーションと影を持つので、画像として表示する
  const mark = iconName === "dropa" || iconName === "song" ? appIcon() : icon(iconName);
  button.append(mark, element("span", "", label));
  button.addEventListener("click", onClick);
  return button;
}

// 曲の行: クリックで詳細、ダブルクリックで開く
let selected = null;

function projectRow(name, path) {
  const button = row("song", name, (event) => {
    if (event.detail === 0) return send({ type: "open", path });  // Enter キー
    selectProject(path, button);
  }, "song");
  button.addEventListener("dblclick", () => send({ type: "open", path }));
  return button;
}

function selectProject(path, button) {
  for (const other of document.querySelectorAll(".row.song.current")) other.classList.remove("current");
  button?.classList.add("current");
  selected = path;
  if (path) send({ type: "inspect", path });
  else renderInfo(null);
}

function renderInfo(info) {
  if (info && info.path !== selected) return;  // 後から選んだ曲を優先する
  if (!info?.ok) {
    $("info").replaceChildren(element("p", "hint", t(info ? "info.failed" : "info.hint")));
    return;
  }
  const date = (seconds) => seconds
    ? new Date(seconds * 1000).toLocaleString("ja-JP", { dateStyle: "medium", timeStyle: "short" })
    : t("info.unknown");
  const size = info.size < 1048576 ? `${Math.max(1, Math.round(info.size / 1024))} KB` : `${(info.size / 1048576).toFixed(1)} MB`;
  const list = element("dl");
  for (const [key, value] of [["info.created", date(info.createdAt)], ["info.modified", date(info.modifiedAt)],
    ["label.bpm", info.bpm], ["info.tracks", info.tracks], ["info.size", size]]) {
    const pair = element("div");
    pair.append(element("dt", "", t(key)), element("dd", "", String(value)));
    list.append(pair);
  }
  $("info").replaceChildren(element("h3", "", info.name), list);
}

const listItem = (child) => { const li = element("li"); li.append(child); return li; };

function load(key, fallback) {
  try { return JSON.parse(localStorage.getItem(key)) ?? fallback; } catch { return fallback; }
}
function store(key, value) {
  try { localStorage.setItem(key, JSON.stringify(value)); } catch { /* 保存できなくても使える */ }
}

// ---- 最初の画面 ----
function renderPlaces() {
  $("places").replaceChildren(...places.map((place) =>
    row(place.kind, place.label ?? t(`place.${place.kind}`), () => send({ type: "browse", path: place.path }),
      place.path === folder?.path ? "current" : "")));
}

function renderFolder() {
  $("crumbs").replaceChildren(...folder.parts.map((part) => {
    const button = element("button", "", part.name);
    button.type = "button";
    button.addEventListener("click", () => send({ type: "browse", path: part.path }));
    return button;
  }));
  $("entries").replaceChildren(
    ...folder.projects.map((p) => listItem(projectRow(p.name, p.path))),
    ...folder.folders.map((f) => listItem(row("folder", f.name, () => send({ type: "browse", path: f.path })))));
  $("folder-name").value = "";
  selectProject(null);
  renderPlaces();
  checkName();
}

function renderRecent() {
  const recent = load("recent", []);
  $("recent-title").hidden = recent.length === 0;
  $("recent").replaceChildren(...recent.map((p) =>
    listItem(projectRow(p.name, p.path))));
}

// 作れない理由があればボタンを止め、保存先の表示を赤くする
function checkName() {
  const name = $("name").value;
  const badName = /[<>:"/\\|?*]/.test(name) || /[. ]$/.test(name);
  const file = `${name}.dropa`;
  const exists = folder?.projects.some((p) => p.name.toLowerCase() === file.toLowerCase()) ?? false;
  $("name").classList.toggle("bad", badName || exists);
  $("create").disabled = !name || badName || exists || !folder;
  const separator = folder?.path.endsWith("\\") ? "" : "\\";
  $("target").textContent = folder ? `${folder.path}${separator}${name ? file : ""}` : "";
  $("target").classList.toggle("bad", exists);
}

// ---- 編集画面 ----
// 選択は画面だけの状態なので、曲には保存しない
let selectedTrack = null;

function selectTrack(id) {
  selectedTrack = id;
  for (const item of $("tracks").children) item.classList.toggle("selected", Number(item.dataset.id) === id);
}

// 名前の変更中の状態。一覧が描き直されても入力は続けられる
let renaming = null;  // { id, text }
let rebuildingTracks = false;

const defaultName = (track) => t(track.drum ? "track.drum" : "track.placeholder", track.id);
const trackName = (track) => track.name || defaultName(track);

function nameEditor(track) {
  const input = element("input", "name-input");
  input.value = renaming.text;
  input.maxLength = 60;
  input.setAttribute("aria-label", t("track.rename"));
  const finish = (commit) => {
    if (renaming?.id !== track.id) return;
    const name = renaming.text.trim();
    renaming = null;
    input.replaceWith(nameLabel(track, commit && name !== defaultName(track) ? name : track.name));
    if (commit && name !== trackName(track)) send({ type: "renameTrack", id: track.id, name });
  };
  input.addEventListener("input", () => { renaming.text = input.value; });
  input.addEventListener("keydown", (event) => {
    if (event.isComposing) return;  // 日本語変換の確定の Enter は無視する
    if (event.key === "Enter" || event.key === "Escape") {
      event.preventDefault();
      event.stopPropagation();
      finish(event.key === "Enter");
    }
  });
  input.addEventListener("blur", () => { if (!rebuildingTracks) finish(true); });
  return input;
}

function nameLabel(track, name = track.name) {
  const label = element("span", "name", name || defaultName(track));
  label.title = t("track.rename");
  label.addEventListener("dblclick", () => {
    renaming = { id: track.id, text: label.textContent };
    const input = nameEditor({ ...track, name });
    label.replaceWith(input);
    input.focus();
    input.select();
  });
  return label;
}

function createTrackElement(track) {
  const item = element("li", knownIds.has(track.id) ? "track" : "track new");
  const remove = element("button", "remove");
  remove.title = t("track.remove");
  remove.append(icon("cross"));
  remove.addEventListener("click", () => send({ type: "removeTrack", id: track.id }));
  const peek = element("button", "peek");
  peek.title = t("track.peek");
  peek.setAttribute("aria-pressed", String(peeked().has(track.id)));
  peek.append(icon("peek"));
  peek.addEventListener("click", () => togglePeek(track.id));
  // 左は名前と操作、右は時間軸のレーン(MIDI などを置く場所)
  const head = element("div", "track-head");
  const volume = trackVolume(track.id);
  item.showVolume = volume.show;
  const toggles = ["mute", "solo"].map((key) => {
    const button = element("button", `ms ${key}`, key[0].toUpperCase());
    button.type = "button";
    button.title = t(`mixer.${key}`);
    button.addEventListener("click", () => {
      const now = project.tracks.find((other) => other.id === track.id);
      if (!now) return;
      const { volume, pan, mute, solo } = now;
      send({ type: "setChannel", id: track.id, volume, pan, mute, solo, [key]: !now[key], commit: true });
    });
    return button;
  });
  item.showMix = (now) => {
    const soloing = project.tracks.some((other) => other.solo);
    toggles[0].setAttribute("aria-pressed", String(!!now.mute));
    toggles[1].setAttribute("aria-pressed", String(!!now.solo));
    item.classList.toggle("silent", !!(now.mute || (soloing && !now.solo)));
  };
  item.showMix(track);
  item.dataset.color = (track.id - 1) % 6;
  head.append(renaming?.id === track.id ? nameEditor(track) : nameLabel(track), ...toggles, volume.node, peek, remove);
  item.append(head, createLane(track));
  item.dataset.id = track.id;
  item.dataset.name = trackName(track);
  item.classList.toggle("selected", track.id === selectedTrack);
  item.addEventListener("pointerdown", (event) => {
    if (!event.target.closest(".ms") && !remove.contains(event.target) && !peek.contains(event.target) && !volume.node.contains(event.target)) selectTrack(track.id);
  });
  return item;
}

// 残るトラックの部品はそのまま使う。消えるものは畳んでから取り除く
function renderTracks() {
  const list = $("tracks");
  const old = new Map([...list.querySelectorAll(".track:not(.leaving)")].map((item) => [Number(item.dataset.id), item]));
  rebuildingTracks = true;
  let at = 0;
  for (const track of project.tracks) {
    let item = old.get(track.id);
    old.delete(track.id);
    if (item) {
      updateLane(item.querySelector(".lane"), track);
      item.showVolume(track.volume);
      item.showMix(track);
      if (item.dataset.name !== trackName(track) && renaming?.id !== track.id) {
        item.dataset.name = trackName(track);
        const label = nameLabel(track);
        item.querySelector(".name, .name-input").replaceWith(label);
        animate(label, [{ opacity: 0 }, { opacity: 1 }], 220);
      }
    } else {
      item = createTrackElement(track);
    }
    while (list.children[at]?.classList.contains("leaving")) at++;
    if (list.children[at] !== item) list.insertBefore(item, list.children[at] ?? null);
    at++;
  }
  for (const [id, item] of old) {
    if (renaming?.id === id) renaming = null;
    leave(item, [{ height: `${item.offsetHeight}px`, opacity: 1, transform: "none" },
      { height: "0px", opacity: 0, transform: "translateX(-1.5rem)", marginTop: "-0.15rem" }], 220);
  }
  rebuildingTracks = false;
  showFocus();
  window.pruneRegion?.();
  window.showPeekButtons?.();
}

function renderState(next) {
  const opened = next && next.path !== project?.path;
  if (opened) {
    selectedTrack = null;
    window.clearRegion?.();
    closeRoll(true);
    showMixer(false);
    for (const strip of strips.values()) { meters.delete(strip.meter); strip.node.remove(); }
    strips.clear();
    renaming = null;
    $("tracks").replaceChildren();
    animate($("editor"), [{ opacity: 0, transform: "translateY(0.6rem)" }, { opacity: 1, transform: "none" }], 260);
    knownIds = new Set(next.tracks.map((t) => t.id));
    store("recent", [{ name: next.name, path: next.path },
      ...load("recent", []).filter((p) => p.path !== next.path)].slice(0, 8));
  }
  if (!next && project) { $("name").value = ""; renderRecent(); checkName(); }
  project = next;

  document.body.classList.toggle("has-project", !!project);
  $("start").hidden = !!project;
  $("editor").hidden = !project;
  document.title = project ? `${t("app.name")} - ${project.name}` : t("app.name");
  if (!project) { window.drawWave?.(); return closeRoll(true); }

  $("title").textContent = project.name;
  $("title").title = project.path;
  $("dirty").classList.toggle("on", project.dirty);
  $("dirty").classList.toggle("failed", project.saveFailed);
  $("dirty").title = t(project.saveFailed ? "status.saveFailed" : "status.dirty");
  if (document.activeElement !== $("bpm")) $("bpm").value = project.bpm;

  const added = project.tracks.some((t) => !knownIds.has(t.id));
  renderTracks();
  renderMaster();
  knownIds = new Set(project.tracks.map((t) => t.id));
  if (added) $("tracks").scrollTop = $("tracks").scrollHeight;
  renderRoll();
  renderMixer();
}

function shake(node) {
  node.classList.remove("shake");
  void node.offsetWidth;  // アニメーションをやり直す
  node.classList.add("shake");
}

function showError(where) {
  notify(where === "audio" ? "status.audioFailed" : `error.${where}`, true);
  if (where === "audio") {
    shake($("play"));
    $("play").title = t("status.audioFailed");
  }
  if (where === "create") shake($("create-form"));
  if (where === "newFolder") shake($("folder-form"));
  if (where === "folder" || where === "open") {
    shake($("start"));
    if (folder) send({ type: "browse", path: folder.path });
  }
}

// ---- テーマ ----
// 目盛りは幅に入る小節数だけ作り、再生がはみ出したら次のページへ送る。中ボタンで引くと好きな位置へ動かせる
let transport = { playing: false, beat: 0 };
let viewBar = 0;  // 左端の小節(0始まり。掴んで動かすと小数になる)
let followed = 0;  // 最後に追いかけた再生位置
const barsInView = () => Number($("ruler").dataset.count ?? 0);

function panTimeline(from, dx) {
  if (!barsInView()) return;
  viewBar = Math.max(0, from - (dx / $("ruler").clientWidth) * barsInView());
  renderRuler();
  if (!frame) movePlayhead();
}

function renderRuler() {
  const ruler = $("ruler");
  if (!ruler.clientWidth) return;
  const rem = parseFloat(getComputedStyle(document.documentElement).fontSize);
  const count = Math.max(1, Math.floor(ruler.clientWidth / (7 * rem)));
  const panning = document.body.classList.contains("panning");
  if (ruler.dataset.project !== String(project?.path)) {
    ruler.dataset.project = project?.path;
    viewBar = 0;
  }
  // 再生位置が動いて画面の外へ出た時だけ追いかける(見たい所へ動かした後は、そのままにする)
  if (!panning && transport.beat !== followed) {
    followed = transport.beat;
    const bar = Math.floor(transport.beat / 4);
    if (bar < viewBar || bar >= viewBar + count) viewBar = bar - (bar % count);
  }
  const first = Math.floor(viewBar);
  if (ruler.dataset.count !== String(count) || ruler.dataset.base !== String(first)) {
    if (!panning && ruler.dataset.base && ruler.dataset.base !== String(first)) animate(ruler, [{ opacity: 0.2 }, { opacity: 1 }], 240);
    Object.assign(ruler.dataset, { count, base: first });
    ruler.replaceChildren(...Array.from({ length: count + 1 }, (_, i) => {  // 端が欠けないように1つ多く
      const node = element("div", "bar");
      node.append(element("b", "", String(first + i + 1)), ...Array.from({ length: 4 }, () => element("i")));
      return node;
    }));
  }
  ruler.dataset.first = viewBar;
  ruler.style.setProperty("--shift", viewBar - first);
  ruler.style.setProperty("--bars", count);
  $("arrange").style.setProperty("--first", viewBar * 4);
  $("arrange").style.setProperty("--count", count * 4);
  const now = transport.playing ? transport.beat - first * 4 : -1;
  ruler.querySelectorAll("i").forEach((tick, i) => tick.classList.toggle("now", i === now));
  window.drawWave?.();
}
new ResizeObserver(() => { renderRuler(); if (!frame) movePlayhead(); }).observe($("ruler"));

// ---- 目盛りを押すと、そこ(一番近い拍)へ再生位置を移す。引いている間もついてくる ----
// 再生中は鳴らし直しになるので、離した時にまとめて移す
function seekOnPress(node, beatAt) {
  node.addEventListener("pointerdown", (event) => {
    if (event.button !== 0 || !project) return;
    let sent = null, target = 0;
    const commit = () => { if (target !== sent) send({ type: "seek", beat: (sent = target) }); };
    const pick = (x) => {
      target = Math.max(0, Math.round(beatAt(x)));
      if (!transport.playing) commit();
    };
    pick(event.clientX);
    const x = event.clientX;
    drag(node, event, (dx) => pick(x + dx), commit);
  });
}
seekOnPress($("ruler"), (x) => {
  const box = $("ruler").getBoundingClientRect(), pad = parseFloat(getComputedStyle($("ruler")).paddingLeft);
  return viewBar * 4 + ((x - box.x - pad) / (box.width - pad * 2)) * barsInView() * 4;
});

// 拍の間は画面側で時間から補間して、再生バーをなめらかに動かす
let beatStarted = 0;
let frame = 0;

function movePlayhead() {
  const within = transport.playing ? Math.min(1, ((performance.now() - beatStarted) * (project?.bpm ?? 120)) / 60000) : 0;
  const first = Number($("ruler").dataset.first ?? 0) * 4;
  const count = barsInView() * 4;
  if (count) {
    const at = (transport.beat + within - first) / count;
    $("playhead").style.setProperty("--at", at);
    $("playhead").classList.toggle("away", at < 0 || at > 1);
  }
  window.moveRollHead?.(transport.beat + within);
  frame = transport.playing ? requestAnimationFrame(movePlayhead) : 0;
}

function renderTransport(next) {
  if (next.beat !== transport.beat || !transport.playing) beatStarted = performance.now();
  transport = next;
  const { playing, metronome, beat } = next;
  renderRuler();
  if (!frame) movePlayhead();
  document.body.classList.toggle("playing", playing);
  $("play").title = t(playing ? "transport.stop" : "transport.play");
  $("metronome").setAttribute("aria-pressed", String(metronome));
  showPosition();
}

// 小節.拍。標準スタイルは桁をそろえて、数字が動いても揺れないようにする
function showPosition() {
  const bar = String(Math.floor(transport.beat / 4) + 1);
  const studio = document.documentElement.dataset.style === "studio";
  $("position").textContent = `${studio ? bar.padStart(3, "0") : bar}.${(transport.beat % 4) + 1}`;
}

function applyStyle(name) {
  const style = name === "kawaii" ? "kawaii" : "studio";
  document.documentElement.dataset.style = style;
  for (const button of document.querySelectorAll("#settings [data-style-name]")) {
    button.setAttribute("aria-pressed", String(button.dataset.styleName === style));
  }
  // ミキサーを開くボタンは、標準では右上、kawaii では再生ボタンの並びに置く
  if (style === "studio") document.querySelector(".tools").prepend($("mixer-button"));
  else $("island").insertBefore($("mixer-button"), $("position").parentElement);
  store("style", style);
  showPosition();
  renderRuler();
  if (!frame) movePlayhead();
  window.renderMixer?.();
}

function applyTheme(name) {
  document.documentElement.dataset.theme = name;
  for (const swatch of document.querySelectorAll("#settings [data-theme-name]")) {
    swatch.setAttribute("aria-pressed", String(swatch.dataset.themeName === name));
  }
  store("theme", name);
  window.drawWave?.();
}

function applySize(name) {
  document.documentElement.dataset.size = name;
  for (const button of document.querySelectorAll("#settings [data-size-name]")) {
    button.setAttribute("aria-pressed", String(button.dataset.sizeName === name));
  }
  store("size", name);
  renderRuler();  // 1小節の幅も文字の大きさに合わせて変わる
  window.renderMixer?.();
}

// ---- 操作 ----
for (const button of document.querySelectorAll("#settings [data-size-name]")) {
  button.addEventListener("click", () => applySize(button.dataset.sizeName));
}
for (const button of document.querySelectorAll("#settings [data-style-name]")) {
  button.addEventListener("click", () => applyStyle(button.dataset.styleName));
}
for (const swatch of document.querySelectorAll("#settings [data-theme-name]")) {
  swatch.addEventListener("click", () => applyTheme(swatch.dataset.themeName));
}
for (const button of document.querySelectorAll("[data-window]")) {
  button.addEventListener("click", () => send(`window ${button.dataset.window}`));
}
$("resize-top").addEventListener("mousedown", (event) => {
  if (event.button === 0) send("window resizeTop");
});
// ボタンはコマンドを呼ぶだけ
for (const [id, command] of [["play", "transport.toggle"], ["metronome", "transport.metronome"],
  ["add", "track.add"], ["home", "project.close"]]) {
  $(id).addEventListener("click", () => runCommand(command));
}
$("bpm").addEventListener("change", () => {
  const bpm = Number($("bpm").value);
  $("bpm").blur();
  if (bpm) send({ type: "setBpm", bpm });
});
$("name").addEventListener("input", checkName);
$("create-form").addEventListener("submit", (event) => {
  event.preventDefault();
  if (!$("create").disabled) {
    send({ type: "create", name: $("name").value, bpm: Number($("new-bpm").value) || 120 });
  }
});
$("folder-form").addEventListener("submit", (event) => {
  event.preventDefault();
  if ($("folder-name").value) send({ type: "newFolder", name: $("folder-name").value });
});
host?.addEventListener("message", ({ data }) => {
  if (data.type === "state") renderState(data.project);
  if (data.type === "transport") renderTransport(data);
  if (data.type === "padAudio") receivePad(data);
  if (data.type === "meters") { renderMeters(data); window.addWave?.(data.wave); }
  if (data.type === "folder") { folder = data; renderFolder(); }
  if (data.type === "places") { places = data.places; renderPlaces(); }
  if (data.type === "info") renderInfo(data);
  if (data.type === "plugins") receivePlugins(data);
  if (data.type === "pluginFolder") addPluginFolder(data.path);
  if (data.type === "notice") notify(data.key, data.failed);
  if (data.type === "error") showError(data.where);
  if (data.type === "window") document.documentElement.classList.toggle("maximized", data.maximized);
});

// 設定パネル: 歯車で開閉し、外側のクリックと Esc で閉じる
const settings = document.getElementById("settings");
const settingsButton = document.getElementById("settings-button");

function showSettings(open) {
  settings.hidden = !open;
  settingsButton.setAttribute("aria-expanded", String(open));
  document.body.classList.toggle("settings-open", open);
}

settingsButton.addEventListener("click", () => showSettings(settings.hidden));
document.addEventListener("pointerdown", (event) => {
  if (!settings.contains(event.target) && !settingsButton.contains(event.target)) showSettings(false);
});

applyLanguage();
applyStyle(load("style", "studio"));
applyTheme(load("theme", "night"));
applySize(load("size", "medium"));
renderRecent();

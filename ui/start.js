"use strict";

// ---- 最初の画面: 場所・フォルダの中身・曲の詳細・作成 ----
// 曲の行: クリックで詳細、ダブルクリックで開く
let selected = null;

function projectRow(name, path) {
  const button = row("song", name, (event) => {
    if (event.detail === 0) return openFile(path);  // Enter キー
    selectProject(path, button);
  }, "song");
  button.addEventListener("dblclick", () => openFile(path));
  button.dataset.path = path;
  button.draggable = true;  // フォルダへ引いて移せる(filedrop.js)
  return button;
}

// Cakewalk の曲。開くと隣に Dropa の曲を作る
function cakewalkRow(name, path) {
  const button = row("import", name, (event) => {
    if (event.detail === 0) return openFile(path);
    selectProject(path, button);
  }, "cakewalk");
  button.addEventListener("dblclick", () => openFile(path));
  button.dataset.path = path;
  return button;
}

// 開いている間は全部の操作を受け止める。連打が次の画面のボタン(トラックを消すなど)に届かないようにする
let opening = null;  // { timer } 読み込みが終わり、連打が止むのを待っている

function openFile(path) {
  if (opening) return;
  opening = { timer: 0, ready: false };
  $("opening").hidden = false;
  send({ type: "open", path });
}

function openSettle() {
  if (!opening?.ready) return;
  clearTimeout(opening.timer);
  opening.timer = setTimeout(() => { opening = null; $("opening").hidden = true; }, 350);
}

function openDone() {
  if (!opening) return;
  opening.ready = true;
  openSettle();
}

for (const type of ["pointerdown", "pointerup", "click", "dblclick", "contextmenu", "keydown", "wheel"]) {
  window.addEventListener(type, (event) => {
    if (!opening) return;
    event.preventDefault();
    event.stopImmediatePropagation();
    if (type === "pointerdown" || type === "keydown") openSettle();
  }, { capture: true, passive: false });
}

function selectProject(path, button) {
  for (const other of document.querySelectorAll(".row.song.current, .row.cakewalk.current")) other.classList.remove("current");
  button?.classList.add("current");
  selected = path;
  if (path) send({ type: "inspect", path });
  else renderInfo(null);
}

let shownInfo = "";

function renderInfo(info) {
  if (info && info.path !== selected) return;  // 後から選んだ曲を優先する
  // 同じ中身は作り直さない(ダブルクリックの2回目で、出てくる動きがもう一度走らないように)
  const signature = JSON.stringify(info ?? null);
  if (signature === shownInfo && $("info").firstChild) return;
  shownInfo = signature;
  if (!info?.ok) {
    $("info").replaceChildren(element("p", "hint", t(info ? "info.failed" : "info.hint")));
    return;
  }
  const date = (seconds) => seconds === undefined ? null : seconds
    ? new Date(seconds * 1000).toLocaleString("ja-JP", { dateStyle: "medium", timeStyle: "short" })
    : t("info.unknown");
  const size = info.size < 1048576 ? `${Math.max(1, Math.round(info.size / 1024))} KB` : `${(info.size / 1048576).toFixed(1)} MB`;
  const list = element("dl");
  for (const [key, value] of [["info.created", date(info.createdAt)], ["info.modified", date(info.modifiedAt)],
    ["label.bpm", info.bpm], ["info.tracks", info.tracks], ["info.size", size]]) {
    if (value === null) continue;  // 記録の無い項目は出さない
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
  $("places").replaceChildren(...places.map((place) => {
    const button = row(place.kind, place.label ?? t(`place.${place.kind}`), () => send({ type: "browse", path: place.path }),
      place.path === folder?.path ? "current" : "");
    button.dataset.drop = place.path;
    return button;
  }));
}

function renderFolder() {
  $("crumbs").replaceChildren(...folder.parts.map((part) => {
    const button = element("button", "", part.name);
    button.type = "button";
    button.dataset.drop = part.path;
    button.addEventListener("click", () => send({ type: "browse", path: part.path }));
    return button;
  }));
  $("entries").replaceChildren(
    ...folder.projects.map((p) => listItem(projectRow(p.name, p.path))),
    ...(folder.cakewalk ?? []).map((p) => listItem(cakewalkRow(p.name, p.path))),
    ...folder.folders.map((f) => {
      const into = () => send({ type: "browse", path: f.path });
      // 曲と同じで、ダブルクリックで入る。1回で入ると、勢いで中の曲まで押してしまう
      const button = row("folder", f.name, (event) => { if (event.detail === 0) into(); });  // Enter キー
      button.addEventListener("dblclick", into);
      button.dataset.path = f.path;
      button.classList.add("folder");
      window.paintFolder?.(button, f.path);
      return listItem(button);
    }));
  window.markCut?.();
  keepSearch();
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

// ファイル名にできない名前(src/core/FolderBrowser.cpp の isValidFileName と同じ決まり)
const badFileName = (name) => /[<>:"/\\|?*\x00-\x1f]/.test(name) || /[. ]$/.test(name) ||
  /^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\.|$)/i.test(name) || new TextEncoder().encode(name).length > 200;

// 作れない理由があればボタンを止め、保存先の表示を赤くする
function checkName() {
  const name = $("name").value;
  const badName = !!name && badFileName(name);
  const file = `${name}.dropa`;
  const exists = folder?.projects.some((p) => p.name.toLowerCase() === file.toLowerCase()) ?? false;
  $("name").classList.toggle("bad", badName || exists);
  $("create").disabled = !name || badName || exists || !folder;
  const separator = folder?.path.endsWith("\\") ? "" : "\\";
  $("target").textContent = folder ? `${folder.path}${separator}${name ? file : ""}` : "";
  $("target").classList.toggle("bad", exists);
}


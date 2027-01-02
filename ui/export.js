"use strict";

// 書き出しの画面: 形式と分け方を選ぶと、出来るファイルがそのまま並ぶ。作るのは C++ 側
const exportOptions = { format: "wav24", quality: 0.6, split: false, container: "folder", pattern: "{song}_{track}",
  center: false, dry: false, songFolder: true, folder: "", ...load("export", {}) };
let exportState = { running: false, progress: 0, error: "", done: "", folder: "" };

function showExport(open) {
  const opening = open && $("export").hidden;
  $("export").hidden = !open;
  if (!opening) return;
  exportState.done = exportState.error = "";
  send({ type: "exportInfo" });
  renderExport();
}

function changeExport(changes) {
  Object.assign(exportOptions, changes);
  store("export", exportOptions);
  exportState.done = exportState.error = "";
  renderExport();
}

// C++ の fileName と同じ置き換え
function exportFileName(text) {
  const name = text.replace(/[\u0000-\u001f<>:"/\\|?*]/g, "_").replace(/[. ]+$/, "");
  if (!name) return "track";
  return /^(con|prn|aux|nul|com\d|lpt\d)(\.|$)/i.test(name) ? `_${name}` : name;
}

// 鳴るトラックだけ(ミュート、ソロの外、中身の無いものは書き出さない)
function exportTracks() {
  const tracks = project?.tracks ?? [], solo = tracks.some((track) => track.solo);
  return tracks.filter((track) => !track.mute && (!solo || track.solo) && track.volume > 0 &&
    (track.audio ? track.clips?.length : track.notes?.length));
}

function exportNames(pattern = exportOptions.pattern) {
  const tracks = exportTracks(), song = project?.name ?? "", used = new Set();
  if (!exportOptions.split) return tracks.length ? [exportFileName(song)] : [];
  return tracks.map((track, i) => {
    const values = { song, track: trackName(track), no: String(i + 1).padStart(2, "0") };
    const base = exportFileName(pattern.replace(/\{(song|track|no)\}/g, (_, key) => values[key]));
    let name = base;
    for (let n = 1; used.has(name); n++) name = `${base}_${n}`;
    used.add(name);
    return name;
  });
}

function renderExport() {
  if ($("export").hidden || !project) return;
  const o = exportOptions;
  for (const group of document.querySelectorAll("#export [data-option]")) {
    for (const button of group.children) button.setAttribute("aria-pressed", String(String(o[group.dataset.option]) === button.dataset.value));
  }
  for (const id of ["dry", "center", "songFolder"]) $(`export-${id}`).setAttribute("aria-pressed", String(o[id]));
  $("export-quality-row").hidden = o.format !== "ogg";
  $("export-quality").value = Math.round(o.quality * 10);
  $("export-split-rows").hidden = !o.split;
  if (document.activeElement !== exportPattern) exportPattern.value = shownPattern(o.pattern);

  const song = exportFileName(project.name), extension = o.format === "ogg" ? ".ogg" : ".wav";
  const base = (o.folder || exportState.folder).replace(/[\\/]+$/, "");
  const parts = [base, o.songFolder ? song : ""];
  if (o.split && o.container !== "none") parts.push(o.container === "zip" ? `${song}_stems.zip` : `${song}_stems`);
  const path = parts.filter(Boolean).join("\\");
  $("export-path").textContent = $("export-path").title = path;
  $("export-reset").hidden = !o.folder;

  const names = exportNames();
  $("export-files").replaceChildren(...names.map((name) => {
    const row = element("li");
    row.append(icon("wavefile"), element("span", "", name), element("small", "", extension));
    return row;
  }));
  $("export-none").hidden = names.length > 0;

  const running = exportState.running;
  document.body.classList.toggle("exporting", running);
  $("export-run").hidden = running;
  $("export-run").disabled = !names.length;
  $("export-progress").hidden = !running;
  $("export-progress").style.setProperty("--v", exportState.progress);
  $("export-percent").textContent = `${Math.floor(exportState.progress * 100)}%`;
  $("export-result").dataset.state = exportState.error ? "failed" : exportState.done ? "done" : "";
  $("export-result").hidden = !exportState.error && !exportState.done;
  $("export-result-text").textContent = exportState.error ? t(`export.error.${exportState.error}`) : exportState.done;
  $("export-result").title = exportState.done;
  for (const node of document.querySelectorAll("#export-settings button:not(#export-bar *), #export-settings input")) node.disabled = running;
}

function receiveExport(data) {
  exportState = data;
  renderExport();
}

function startExport() {
  const names = Object.fromEntries(project.tracks.map((track) => [track.id, trackName(track)]));
  exportState = { ...exportState, running: true, progress: 0, error: "", done: "" };
  renderExport();
  send({ type: "export", ...exportOptions, names });
}

// 名前の付け方は自由に書ける。差し込む所は {曲名} のように見せて、中では {song} で持つ
const kTokens = [["song", "export.tokenSong"], ["no", "export.tokenNo"], ["track", "export.tokenTrack"]];
const shownPattern = (pattern) => kTokens.reduce((text, [key, name]) => text.split(`{${key}}`).join(`{${t(name)}}`), pattern);
const storedPattern = (text) => kTokens.reduce((pattern, [key, name]) => pattern.split(`{${t(name)}}`).join(`{${key}}`), text);

const exportPattern = element("input");
exportPattern.id = "export-pattern";
exportPattern.type = "text";
exportPattern.spellcheck = false;
exportPattern.maxLength = 120;
exportPattern.setAttribute("aria-label", t("export.pattern"));
exportPattern.addEventListener("input", () => changeExport({ pattern: storedPattern(exportPattern.value) }));
const exportTokens = element("div", "export-naming");
exportTokens.append(exportPattern, ...kTokens.map(([key, name]) => {
  const button = element("button", "export-token", t(name));
  button.type = "button";
  button.dataset.token = key;
  button.addEventListener("click", () => {  // 書いている位置へ差し込む
    const { value, selectionStart: from, selectionEnd: to } = exportPattern;
    const token = `{${t(name)}}`;
    exportPattern.value = value.slice(0, from) + token + value.slice(to);
    exportPattern.focus();
    exportPattern.setSelectionRange(from + token.length, from + token.length);
    changeExport({ pattern: storedPattern(exportPattern.value) });
  });
  return button;
}));
$("export-split-rows").append(exportTokens);

for (const group of document.querySelectorAll("#export [data-option]")) {
  for (const button of group.children) {
    const value = button.dataset.value;
    button.addEventListener("click", () => changeExport({ [group.dataset.option]: group.dataset.option === "split" ? value === "true" : value }));
  }
}
for (const id of ["dry", "center", "songFolder"]) {
  $(`export-${id}`).addEventListener("click", () => changeExport({ [id]: !exportOptions[id] }));
}
$("export-quality").addEventListener("input", (event) => changeExport({ quality: event.target.value / 10 }));
$("export-folder").addEventListener("click", () => send("window pickFolder"));
$("export-reset").addEventListener("click", () => changeExport({ folder: "" }));
$("export-run").addEventListener("click", startExport);
$("export-cancel").addEventListener("click", () => send({ type: "exportCancel" }));

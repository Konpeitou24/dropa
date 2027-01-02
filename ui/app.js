"use strict";

// 見た目の設定と、部品をつなぐ起動の処理
function applyStyle(name) {
  const style = name === "kawaii" ? "kawaii" : "studio";
  document.documentElement.dataset.style = style;
  for (const button of document.querySelectorAll("#settings [data-style-name]")) {
    button.setAttribute("aria-pressed", String(button.dataset.styleName === style));
  }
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
  ["add", "track.add"], ["home", "project.close"],
  ["record", "transport.record"], ["panic", "transport.panic"]]) {
  $(id).addEventListener("click", () => runCommand(command));
}
$("bpm").addEventListener("change", () => {
  const bpm = Number($("bpm").value);
  $("bpm").blur();
  if (bpm) send({ type: "setBpm", bpm });
});
$("name").addEventListener("input", checkName);
$("folder-name").addEventListener("input", () => {
  const name = $("folder-name").value;
  $("folder-name").classList.toggle("bad", !!name && badFileName(name));
});
$("create-form").addEventListener("submit", (event) => {
  event.preventDefault();
  if (!$("create").disabled) {
    send({ type: "create", name: $("name").value, bpm: Number($("new-bpm").value) || 120 });
  }
});
$("folder-form").addEventListener("submit", (event) => {
  event.preventDefault();
  const folderName = $("folder-name").value;
  if (folderName && !badFileName(folderName)) send({ type: "newFolder", name: $("folder-name").value });
});
function receive(data) {
  if (data.type === "state") { renderState(data.project); renderExport(); openDone(); }
  if (data.type === "transport") renderTransport(data);
  if (data.type === "panel") receivePanel(data);
  if (data.type === "transport" || data.type === "padWave") drumMessage(data);
  if (data.type === "waves") receiveWaves(data.tracks);
  if (data.type === "songKey") receiveSongKey(data.id, data.keys);
  if (data.type === "audioChords") receiveAudioChords(data.beats);
  if (data.type === "recording") receiveRecording(data);
  if (data.type === "pitch") receivePitch(data);
  if (data.type === "cacheUsage") receiveCacheUsage(data.bytes);
  if (data.type === "audio") receiveAudio(data);
  if (data.type === "audioDevices") receiveDevices(data);
  if (data.type === "update") receiveUpdate(data);
  if (data.type === "meters") { renderMeters(data); window.addWave?.(data.wave); }
  if (data.type === "folder") { folder = data; renderFolder(); }
  if (data.type === "places") { places = data.places; renderPlaces(); }
  if (data.type === "info") renderInfo(data);
  if (data.type === "copied") showCopied(data.paths);
  if (data.type === "midiClipboard") receiveMidiClipboard(data);
  if (data.type === "plugins") receivePlugins(data);
  if (data.type === "pluginFolder") !$("export").hidden ? changeExport({ folder: data.path }) : addPluginFolder(data.path);
  if (data.type === "export") receiveExport(data);
  if (data.type === "notice") notify(data.key, data.failed);
  if (data.type === "error") showError(data.where);
  if (data.type === "window") document.documentElement.classList.toggle("maximized", data.maximized);
}
// 知らせは画面の読み込み中にも届く。受け取る側は後ろのファイルにあるので、全部読み終えるまで待つ(順は保たれる)
host?.addEventListener("message", ({ data }) => {
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", () => receive(data), { once: true });
  else receive(data);
});

// 「表示と操作」のページ。開け閉めは pages.js が決める
function showSettings(open) {
  $("settings").hidden = !open;
}

applyLanguage();
applyStyle(load("style", "studio"));
applyTheme(load("theme", "night"));
applySize(load("size", "medium"));
renderRecent();

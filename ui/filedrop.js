"use strict";

// 曲選びの画面にフォルダーを落とすと、表示中のフォルダーへコピーする
{
  const start = $("start");
  const browser = start.querySelector(".browser");
  const carrying = (event) => !!event.dataTransfer?.types.includes("Files");
  const show = (on) => browser.classList.toggle("dropping", on);

  start.addEventListener("dragover", (event) => {
    if (!carrying(event)) return;
    event.preventDefault();
    event.stopPropagation();  // ドラムの読み込みより先に受ける
    event.dataTransfer.dropEffect = "copy";
    show(true);
  });
  start.addEventListener("dragleave", (event) => { if (!start.contains(event.relatedTarget)) show(false); });
  start.addEventListener("drop", (event) => {
    if (!carrying(event)) return;
    event.preventDefault();
    event.stopPropagation();
    show(false);
    const files = [...event.dataTransfer.files];
    if (!files.length || !window.chrome?.webview?.postMessageWithAdditionalObjects) return;
    $("opening").hidden = false;  // 大きいフォルダーは時間がかかる
    window.chrome.webview.postMessageWithAdditionalObjects(JSON.stringify({ type: "dropFolders" }), files);
  });
}

// コピーが終わった: できたフォルダーを光らせて、見える所へ出す
function showCopied(paths) {
  $("opening").hidden = true;
  const made = [...document.querySelectorAll("#entries .row")].filter((row) => paths.includes(row.dataset.path));
  for (const row of made) row.classList.add("arrived");
  made[0]?.scrollIntoView({ block: "nearest" });
}

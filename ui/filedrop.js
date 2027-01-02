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

// 一覧の曲を、フォルダの行・左の場所・上のアドレスへ引いて落とすと移す
{
  const start = $("start");
  let carried = null;  // 引いている曲のパス
  let over = null;     // 今の落とし先

  const parent = (path) => path.slice(0, path.lastIndexOf("\\"));
  const same = (a, b) => a.replace(/\\$/, "").toLowerCase() === b.replace(/\\$/, "").toLowerCase();
  const target = (event) => {
    const node = event.target.closest?.("[data-drop], .row.folder");
    const to = node && (node.dataset.drop ?? node.dataset.path);
    return to && !same(to, parent(carried)) ? node : null;  // 今ある場所へは落とせない
  };
  const aim = (node) => {
    over?.classList.remove("receiving");
    over = node;
    over?.classList.add("receiving");
  };
  const end = () => {
    aim(null);
    for (const row of start.querySelectorAll(".row.carried")) row.classList.remove("carried");
    carried = null;
  };

  start.addEventListener("dragstart", (event) => {
    const row = event.target.closest?.(".row.song[data-path]");
    if (!row) return;
    carried = row.dataset.path;
    event.dataTransfer.effectAllowed = "move";
    event.dataTransfer.setData("text/x-dropa-song", carried);
    row.classList.add("carried");
  });
  start.addEventListener("dragover", (event) => {
    if (!carried) return;
    const node = target(event);
    aim(node);
    if (!node) return;
    event.preventDefault();
    event.dataTransfer.dropEffect = "move";
  });
  start.addEventListener("dragleave", (event) => { if (carried && !over?.contains(event.relatedTarget)) aim(null); });
  start.addEventListener("drop", (event) => {
    const node = carried && target(event);
    if (!node) return;
    event.preventDefault();
    send({ type: "moveProject", path: carried, to: node.dataset.drop ?? node.dataset.path });
    forgetRecent(carried);
    end();
  });
  // 一覧が描き直されても届くように、document で受ける
  document.addEventListener("dragend", end);
}

"use strict";

// 曲選びの画面の右クリック: 新しいフォルダー・コピー・切り取り・貼り付け・パスのコピー・削除
let fileClip = null;  // { path, move }

function markCut() {
  for (const row of document.querySelectorAll("#start .row[data-path]")) {
    row.classList.toggle("cut", !!fileClip?.move && row.dataset.path === fileClip.path);
  }
}

function forgetRecent(path) {
  store("recent", load("recent", []).filter((p) => p.path !== path));
  renderRecent();
}

function pickFile(path, move) {
  fileClip = { path, move };
  markCut();
}

function pasteFile() {
  const { path, move } = fileClip;
  send({ type: "pasteProject", path, move });
  if (!move) return;
  fileClip = null;
  forgetRecent(path);
}

function removeFile(path) {
  if (fileClip?.path === path) fileClip = null;
  send({ type: "trashProject", path });
  forgetRecent(path);
}

$("start").addEventListener("contextmenu", (event) => {
  if (event.target.closest("input")) return;
  const row = event.target.closest(".row[data-path]");
  if (!row && !event.target.closest(".browser")) return;
  event.preventDefault();
  const path = row?.dataset.path ?? folder?.path;
  const song = !!row?.classList.contains("song");
  if (song) selectProject(path, row);
  const paste = { label: t("menu.pasteFile"), icon: "paste", disabled: !fileClip, run: pasteFile };
  const copyPath = { label: t("menu.copyPath"), icon: "path", disabled: !path, run: () => navigator.clipboard.writeText(path) };
  openMenu(event.clientX, event.clientY, song ? [
    { label: t("menu.copy"), icon: "copy", run: () => pickFile(path, false) },
    { label: t("menu.cut"), icon: "cut", run: () => pickFile(path, true) },
    paste, copyPath,
    { label: t("menu.reveal"), icon: "folder", run: () => send({ type: "revealProject", path }) }, "-",
    { label: t("menu.delete"), icon: "trash", run: () => removeFile(path) },
  ] : [
    { label: t("menu.newFolder"), icon: "folder", run: () => newFolderRow() },
    paste, copyPath,
    ...(row?.classList.contains("folder") ? [{ label: t("menu.folderLook"), icon: "folder", run: () => chooseFolderLook(path) }] : []),
  ]);
});

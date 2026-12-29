"use strict";

// 新しい版の中身を右のペインで見せて、今すぐ更新するか後にするかを選ぶ
let updatePane = null;
let updateFound = { current: "", next: "", notes: "" };

// 配布ページの説明文から、変更点の行だけを拾う
const noteLines = (text) => text.split("\n").map((line) => line.trim())
  .filter((line) => /^[-*] /.test(line) && !line.includes("http"))
  .map((line) => line.slice(2));

function closeUpdatePane() {
  updatePane?.remove();
  updatePane = null;
}

// 開いた時に気付けるように、ボタンから吹き出しを出す。版ごとに一度だけで、どこかを押すと引っ込む
let updateTip = null, tipShown = "";

function closeUpdateTip() {
  updateTip?.remove();
  updateTip = null;
}

// しっぽはボタンの真ん中を指す。本体は画面の右端からはみ出さない
function placeUpdateTip() {
  if (!updateTip) return;
  const button = $("update").getBoundingClientRect();
  const centre = button.x + button.width / 2;
  const width = updateTip.offsetWidth;
  const left = Math.max(8, Math.min(centre - width / 2, innerWidth - width - 8));
  updateTip.style.left = `${left}px`;
  updateTip.style.top = `${button.bottom + 6}px`;
  updateTip.style.setProperty("--tail", `${centre - left}px`);
}

function showUpdateTip(version) {
  if (tipShown === version || updatePane) return;
  tipShown = version;
  closeUpdateTip();
  updateTip = element("button");
  updateTip.id = "update-tip";
  updateTip.type = "button";
  updateTip.append(element("b", "", t("update.tip")), element("small", "", version));
  updateTip.addEventListener("click", openUpdatePane);
  document.body.append(updateTip);
  placeUpdateTip();
}

addEventListener("resize", placeUpdateTip);

function openUpdatePane() {
  closeUpdateTip();
  closeUpdatePane();
  updatePane = element("aside");
  updatePane.id = "update-pane";
  const version = element("div", "pane-version");
  version.append(element("span", "", updateFound.current), icon("to"), element("b", "", updateFound.next));
  const list = element("ul");
  noteLines(updateFound.notes).forEach((line, i) => {
    const item = element("li", "", line);
    item.style.setProperty("--i", Math.min(i, 8));
    list.append(item);
  });
  const later = element("button", "pane-later", t("update.later"));
  const now = element("button", "pane-now", t("update.now"));
  later.type = now.type = "button";
  later.addEventListener("click", closeUpdatePane);
  now.addEventListener("click", () => send({ type: "updateApply" }));
  const foot = element("footer");
  foot.append(later, now);
  updatePane.append(element("h2", "", t("update.news")), version, list, foot);
  document.body.append(updatePane);
}

// 更新の知らせを受けるたびに呼ぶ。準備が済んだ状態でなくなったら閉じる
function renderUpdatePane({ state, current, next, notes }) {
  updateFound = { current, next, notes: notes ?? "" };
  if (state === "ready") return queueMicrotask(() => showUpdateTip(next));  // ボタンが出てから場所を測る
  closeUpdateTip();
  closeUpdatePane();
}

$("update").addEventListener("click", () => (updatePane ? closeUpdatePane() : openUpdatePane()));
document.addEventListener("pointerdown", (event) => {
  if (updatePane && !event.target.closest("#update-pane, #update")) closeUpdatePane();
  if (!event.target.closest("#update-tip")) closeUpdateTip();
}, true);
document.addEventListener("keydown", (event) => { if (event.key !== "Escape") return;
  closeUpdateTip();
  closeUpdatePane();
});

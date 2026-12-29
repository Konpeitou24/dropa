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

// プロジェクトの一覧の画面では、押さなくても開いて知らせる。版ごとに一度だけ
let updateReady = false, updateOffered = "";

function offerUpdate() {
  if (!updateReady || project || updatePane || updateOffered === updateFound.next) return;
  updateOffered = updateFound.next;
  openUpdatePane();
}

function openUpdatePane() {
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
  updateReady = state === "ready";
  if (!updateReady) return closeUpdatePane();
  offerUpdate();
}

$("update").addEventListener("click", () => (updatePane ? closeUpdatePane() : openUpdatePane()));
document.addEventListener("pointerdown", (event) => {
  if (updatePane && !event.target.closest("#update-pane, #update")) closeUpdatePane();
}, true);
document.addEventListener("keydown", (event) => { if (event.key === "Escape") closeUpdatePane(); });

"use strict";

// 新しい版の中身を右のペインで見せて、今すぐ更新するか後にするかを選ぶ
let updatePane = null;
let updateFound = { current: "", next: "", notes: "" };

// 配布ページの説明文から、変更点の行だけを拾う
const noteLines = (text) => text.split("\n").map((line) => line.trim())
  .filter((line) => /^[-*] /.test(line) && !line.includes("http"))
  .map((line) => line.slice(2));

// 動いている版に入っている変更点(build.bat が ui に置く)。更新の内容からは、これを除いて見せる
let ownNotes = new Set();
fetch("notes.md").then((answer) => (answer.ok ? answer.text() : ""))
  .then((text) => { ownNotes = new Set(noteLines(text)); })
  .catch(() => {});  // 読めなければ、全部見せる

function closeUpdatePane() {
  updatePane?.remove();
  updatePane = null;
}

// プロジェクトの一覧の画面では、押さなくても開いて知らせる。版ごとに一度だけ
let updatePhase = "", updateOffered = "";
// 「今すぐ更新」を押したら、取得して、済み次第そのまま入れ替える
let updateWanted = false, updateApplying = false;

function installUpdate() {
  updateWanted = true;
  updateApplying = updatePhase === "ready";
  if (!updatePane) openUpdatePane();
  send({ type: updateApplying ? "updateApply" : "updateDownload" });
}

// 取得の残り時間は、始まってからの進み方で見積もる。全部で kLongUpdate 秒以上かかりそうならバーも出す
const kLongUpdate = 5;
let download = null;  // { version, at, percent, left, long }

function measureDownload(version, percent) {
  const now = performance.now();
  if (download?.version !== version) download = { version, at: now, from: percent, percent, left: null, long: false };
  download.percent = percent;
  const elapsed = (now - download.at) / 1000, gained = percent - download.from;
  if (elapsed >= 0.8 && gained > 0) download.left = (elapsed / gained) * (100 - percent);
  download.long ||= elapsed >= kLongUpdate || (download.left !== null && elapsed + download.left >= kLongUpdate);
}

function paintUpdatePane() {
  if (!updatePane) return;
  const busy = updatePhase === "downloading";
  const now = updatePane.querySelector(".pane-now");
  now.disabled = busy;
  now.classList.toggle("spinning", busy && !download.long);  // すぐ終わる時は、ボタンの所でくるくる回す
  const progress = updatePane.querySelector(".pane-progress");
  const failed = updatePhase === "failed";
  progress.hidden = !busy && !failed;
  const bar = progress.querySelector("i");
  bar.hidden = !busy || !download.long;
  if (failed) progress.querySelector("small").textContent = t("update.failed");
  if (!busy) return;
  const left = download.left;
  progress.querySelector("small").textContent = left === null ? t("update.estimating")
    : left < 60 ? t("update.seconds").replace("{n}", Math.max(1, Math.ceil(left)))
      : t("update.minutes").replace("{n}", Math.ceil(left / 60));
  bar.style.setProperty("--v", download.percent / 100);
}

function offerUpdate() {
  if (!updatePhase || project || updatePane || updateOffered === updateFound.next) return;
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
  noteLines(updateFound.notes).filter((line) => !ownNotes.has(line)).forEach((line, i) => {
    const item = element("li", "", line);
    item.style.setProperty("--i", Math.min(i, 8));
    list.append(item);
  });
  const later = element("button", "pane-later", t("update.later"));
  const now = element("button", "pane-now", t("update.now"));
  later.type = now.type = "button";
  later.addEventListener("click", () => {
    updateWanted = false;  // 取得は続けるが、勝手に入れ替えない
    closeUpdatePane();
  });
  now.addEventListener("click", installUpdate);
  const foot = element("footer");
  foot.append(later, now);
  const progress = element("div", "pane-progress");
  progress.append(element("small"), element("i"));
  updatePane.append(element("h2", "", t("update.news")), version, list, progress, foot);
  document.body.append(updatePane);
  paintUpdatePane();
}

// 更新の知らせを受けるたびに呼ぶ。見せる版がなくなったら閉じる
function renderUpdatePane({ state, current, next, notes, percent }) {
  updateFound = { current, next, notes: notes ?? "" };
  const shown = ["available", "downloading", "ready"].includes(state) || (state === "failed" && updateWanted);
  updatePhase = shown ? state : "";
  if (state === "downloading") measureDownload(next, percent);
  else download = null;
  if (state === "failed") updateApplying = false;
  if (!updatePhase) {
    updateWanted = updateApplying = false;
    return closeUpdatePane();
  }
  offerUpdate();
  paintUpdatePane();
  if (state === "ready" && updateWanted && !updateApplying) {
    updateApplying = true;
    send({ type: "updateApply" });
  }
}

// 更新を進めている間は、外を押しても閉じない(知らないうちに再起動しないように)
const dismissUpdatePane = () => { if (!updateWanted || updatePhase === "failed") closeUpdatePane(); };

$("update").addEventListener("click", () => (updatePane ? dismissUpdatePane() : openUpdatePane()));
document.addEventListener("pointerdown", (event) => {
  if (updatePane && !event.target.closest("#update-pane, #update, #update-apply")) dismissUpdatePane();
}, true);
document.addEventListener("keydown", (event) => { if (event.key === "Escape") dismissUpdatePane(); });

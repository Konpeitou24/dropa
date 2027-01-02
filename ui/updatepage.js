"use strict";

// 自動アップデート: 起動時に確認し、新しい版があればタイトルバーにボタンを出す
let updateAuto = load("updateAuto", true);
let updateChannel = load("updateChannel", "stable");  // stable / early / dev

const sendUpdateCheck = () => send({ type: "updateCheck", channel: updateChannel });
const channelButtons = [...document.querySelectorAll("#update-channel button")];

function renderUpdateAuto() {
  $("update-auto").setAttribute("aria-pressed", String(updateAuto));
}

function renderUpdateChannel() {
  for (const button of channelButtons) button.setAttribute("aria-pressed", String(button.dataset.channel === updateChannel));
}

// 種類を選んだら、その場で確認し直す
for (const button of channelButtons) {
  button.addEventListener("click", () => {
    updateChannel = button.dataset.channel;
    store("updateChannel", updateChannel);
    renderUpdateChannel();
    sendUpdateCheck();
  });
}

// 作業中に公開された版にも気づけるように、動いている間も時々確認する。
// 見つかっても右上にボタンを出すだけ。中身を開いて読んでいる間は、確認で閉じないように待つ
const kUpdateEvery = 10 * 60 * 1000;
const autoCheckUpdate = () => { if (updateAuto && !updatePane) sendUpdateCheck(); };
setInterval(autoCheckUpdate, kUpdateEvery);

function receiveUpdate(data) {
  const { state, current, next, percent } = data;
  renderUpdatePane(data);
  const store = state === "store";  // 更新は Microsoft Store が行うので、版の番号だけ見せる
  const local = state === "unsupported";
  $("update-version").textContent = local || !current ? t("update.local") : current;
  $("update-channel").hidden = store;
  $("update-auto").hidden = store;
  $("update-next").textContent = next && state !== "latest" ? next : "";
  $("update-arrow").toggleAttribute("hidden", !$("update-next").textContent);
  $("update-state").textContent = local || store || state === "idle" ? "" : t(`update.${state}`);
  $("update-state").dataset.state = state;
  $("update-bar").hidden = state !== "downloading";
  $("update-bar").style.setProperty("--v", percent / 100);
  const found = state === "available" || state === "ready";
  $("update-check").hidden = local || store || found;
  $("update-check").disabled = state === "checking" || state === "downloading";
  $("update-apply").hidden = !found;
  $("update").hidden = !found && state !== "downloading";
}

$("update-auto").addEventListener("click", () => {
  updateAuto = !updateAuto;
  store("updateAuto", updateAuto);
  renderUpdateAuto();
  if (updateAuto) sendUpdateCheck();
});
$("update-check").addEventListener("click", sendUpdateCheck);
$("update-apply").addEventListener("click", () => installUpdate());

renderUpdateAuto();
renderUpdateChannel();

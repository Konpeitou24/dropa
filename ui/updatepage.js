"use strict";

// 自動アップデート: 起動時に確認し、取得まで済んだらタイトルバーにボタンを出す
let updateAuto = load("updateAuto", true);

const sendUpdateCheck = () => send({ type: "updateCheck" });

function renderUpdateAuto() {
  $("update-auto").setAttribute("aria-pressed", String(updateAuto));
}

function receiveUpdate({ state, current, next, percent }) {
  const local = state === "unsupported";
  $("update-version").textContent = local ? t("update.local") : current;
  $("update-next").textContent = next && state !== "latest" ? next : "";
  $("update-arrow").toggleAttribute("hidden", !$("update-next").textContent);
  $("update-state").textContent = local || state === "idle" ? "" : t(`update.${state}`);
  $("update-state").dataset.state = state;
  $("update-bar").hidden = state !== "downloading";
  $("update-bar").style.setProperty("--v", percent / 100);
  $("update-check").hidden = local || state === "ready";
  $("update-check").disabled = state === "checking" || state === "downloading";
  $("update-apply").hidden = state !== "ready";
  $("update").hidden = state !== "ready";
}

$("update-auto").addEventListener("click", () => {
  updateAuto = !updateAuto;
  store("updateAuto", updateAuto);
  renderUpdateAuto();
  if (updateAuto) sendUpdateCheck();
});
$("update-check").addEventListener("click", sendUpdateCheck);
for (const id of ["update", "update-apply"]) $(id).addEventListener("click", () => send({ type: "updateApply" }));

renderUpdateAuto();

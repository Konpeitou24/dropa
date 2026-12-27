"use strict";

// 先読みの設定: 残す音、ディスクの上限、再生中に待てる長さ。使っている大きさと一括削除もここ
const cacheOptions = { everyTrack: false, capGb: 5, waitSeconds: 3, ...load("cache", {}) };
let cacheUsed = 0;

const sendCacheOptions = () => send({ type: "cacheSettings", ...cacheOptions });

function renderCacheOptions() {
  for (const button of document.querySelectorAll("[data-cache-mode]")) {
    button.setAttribute("aria-pressed", String((button.dataset.cacheMode === "all") === cacheOptions.everyTrack));
  }
  $("cache-cap").value = cacheOptions.capGb;
  $("cache-wait").value = cacheOptions.waitSeconds;
  const gigabytes = cacheUsed / 1024 ** 3;
  $("cache-used").textContent = gigabytes >= 1 ? `${gigabytes.toFixed(1)} GB` : `${Math.round(cacheUsed / 1024 ** 2)} MB`;
  $("cache-bar").style.setProperty("--v", Math.min(1, gigabytes / cacheOptions.capGb));
  $("cache-clear").disabled = !cacheUsed;
}

function changeCacheOptions(changes) {
  Object.assign(cacheOptions, changes);
  store("cache", cacheOptions);
  sendCacheOptions();
  renderCacheOptions();
}

function receiveCacheUsage(bytes) {
  cacheUsed = bytes;
  renderCacheOptions();
}

for (const button of document.querySelectorAll("[data-cache-mode]")) {
  button.addEventListener("click", () => changeCacheOptions({ everyTrack: button.dataset.cacheMode === "all" }));
}
for (const [id, key] of [["cache-cap", "capGb"], ["cache-wait", "waitSeconds"]]) {
  const input = $(id);
  input.addEventListener("change", () => {
    const value = Math.round(Number(input.value));
    changeCacheOptions({ [key]: Math.min(Number(input.max), Math.max(Number(input.min), value || cacheOptions[key])) });
  });
}
$("cache-clear").addEventListener("click", () => send({ type: "cacheClear" }));
// ページを開いた時に、いま使っている大きさを聞く
document.querySelector('#settings-tabs [data-section="cache"]').addEventListener("click", () => send({ type: "cacheUsage" }));

sendCacheOptions();
renderCacheOptions();

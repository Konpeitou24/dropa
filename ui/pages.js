"use strict";

// 画面の切り替え。大きな分類(タブ)の中を、ページで切り替える。
// 一緒に使う画面は同じタブに置く。画面を足す時は areas に名前を足す。
const areas = {
  work: ["edit", "mixer"],    // 制作: 曲を作る時に行き来する画面
  env: ["plugins", "look"],   // 環境: 曲ではなく道具の準備。オーディオ(ASIO)の設定もここ
};
const lastPage = { work: "edit", env: "plugins" };  // タブに戻った時は、前に見ていたページ
let currentPage = "edit";

const areaOf = (page) => Object.keys(areas).find((area) => areas[area].includes(page));
const inEnv = () => areaOf(currentPage) === "env";

function openPage(page) {
  if (page === "mixer" && !project) return;
  currentPage = page;
  lastPage[areaOf(page)] = page;
  renderNav();
  // 「環境」は制作の画面の上に重ねるので、下の画面はそのままにしておく
  if (!inEnv()) showMixer(page === "mixer");
  showPlugins(page === "plugins");
  showSettings(page === "look");
}

const openArea = (area) => openPage(lastPage[area]);

function nextPage() {
  const pages = areas[areaOf(currentPage)];
  openPage(pages[(pages.indexOf(currentPage) + 1) % pages.length]);
}

// プロジェクトを開いた・閉じた時は、制作の最初のページから
function resetPages() {
  lastPage.work = "edit";
  openPage("edit");
}

function renderNav() {
  const area = areaOf(currentPage);
  document.body.dataset.area = area;
  // 「表示と操作」の中の切り替え
function openSection(section) {
  for (const tab of $("settings-tabs").children) tab.setAttribute("aria-selected", String(tab.dataset.section === section));
  for (const group of document.querySelectorAll("#settings [role=group]")) group.hidden = group.dataset.section !== section;
}

for (const tab of $("settings-tabs").children) tab.addEventListener("click", () => openSection(tab.dataset.section));
openSection("look");
for (const button of $("nav-areas").children) button.setAttribute("aria-selected", String(button.dataset.area === area));
  for (const button of $("nav-pages").children) {
    button.hidden = areaOf(button.dataset.page) !== area;
    button.setAttribute("aria-selected", String(button.dataset.page === currentPage));
  }
}

for (const button of $("nav-areas").children) button.addEventListener("click", () => openArea(button.dataset.area));
for (const button of $("nav-pages").children) button.addEventListener("click", () => openPage(button.dataset.page));
renderNav();

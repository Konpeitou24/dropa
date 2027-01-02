"use strict";

// 画面の切り替え。大きな分類(タブ)の中を、ページで切り替える。
// 一緒に使う画面は同じタブに置く。画面を足す時は areas に名前を足す。
const areas = {
  work: ["edit", "mixer", "export"],    // 制作: 曲を作る時に行き来する画面
  env: ["driver", "plugins", "look"],  // 環境: 曲ではなく道具の準備
};
const lastPage = { work: "edit", env: "plugins" };  // タブに戻った時は、前に見ていたページ
let currentPage = "edit";

const areaOf = (page) => Object.keys(areas).find((area) => areas[area].includes(page));
const inEnv = () => areaOf(currentPage) === "env";

// 重ね方の順。後ろの画面へ進む時は右から重ね、戻る時は上の画面を右へ抜く
const depth = ["edit", "mixer", "export", "driver", "plugins", "look"];
const overlays = ["export", ...areas.env];  // 制作の画面の上に重ねるページ
let settleTurn = () => {};

function showPage(page) {
  // 重ねるページの時は、下の画面はそのままにしておく
  if (!overlays.includes(page)) showMixer(page === "mixer");
  followExport(page);
  showDriver(page === "driver");
  showPlugins(page === "plugins");
  showSettings(page === "look");
}

function openPage(page) {
  if ((page === "mixer" || page === "export") && !project) return;
  if (document.body.classList.contains("exporting")) return;
  settleTurn();
  if (page === "export" && exportFloats()) return toggleExportPane();
  const from = currentPage;
  currentPage = page;
  lastPage[areaOf(page)] = page;
  renderNav();
  const forward = depth.indexOf(page) > depth.indexOf(from);
  const top = forward ? page : from;  // 動くのは、上に重なる方
  if (page === from || !project && !areas.env.includes(top)) return showPage(page);
  // ミキサーの開閉は状態をすぐ切り替え、見た目だけ .turning の間残す
  const editor = $("editor");
  if (top === "mixer") editor.classList.add("turning");
  if (!overlays.includes(page)) showMixer(page === "mixer");
  followExport(from === "export" && !exportFloats() ? "export" : page);
  // 移る先と今の画面を両方出して、上の方だけを動かす
  showDriver(page === "driver" || from === "driver");
  showPlugins(page === "plugins" || from === "plugins");
  showSettings(page === "look" || from === "look");
  const node = $({ mixer: "mixer", export: "export", driver: "driver", plugins: "plugins", look: "settings" }[top]);
  node.style.zIndex = overlays.includes(top) ? 10 : "";
  node.classList.toggle("leaving", !forward);
  settleTurn = turn(node, forward, () => {
    node.style.zIndex = "";
    node.classList.remove("leaving");
    editor.classList.remove("turning");
    showPage(currentPage);
  });
}

const openArea = (area) => openPage(lastPage[area]);

function nextPage() {
  // Tab は、行き来して使う画面だけ(書き出しは作り終えてから開く画面なので入れない)
  const pages = areas[areaOf(currentPage)].filter((page) => page !== "export");
  openPage(pages[(pages.indexOf(currentPage) + 1) % pages.length]);
}

// プロジェクトを開いた・閉じた時は、制作の最初のページから
function resetPages() {
  lastPage.work = "edit";
  showExport(false);
  openPage("edit");
}

// 「表示と操作」の中の切り替え
function openSection(section) {
  for (const tab of $("settings-tabs").children) tab.setAttribute("aria-selected", String(tab.dataset.section === section));
  for (const group of document.querySelectorAll("#settings [role=group]")) group.hidden = group.dataset.section !== section;
}

for (const tab of $("settings-tabs").children) tab.addEventListener("click", () => openSection(tab.dataset.section));
openSection("look");

function renderNav() {
  const area = areaOf(currentPage);
  document.body.dataset.area = area;
  for (const button of $("nav-areas").children) button.setAttribute("aria-selected", String(button.dataset.area === area));
  for (const button of $("nav-pages").children) {
    button.hidden = areaOf(button.dataset.page) !== area;
    button.setAttribute("aria-selected", String(button.dataset.page === currentPage));
    button.classList.toggle("opened", button.dataset.page === "export" && exportFloats() && !$("export").hidden);
  }
}

for (const button of $("nav-areas").children) button.addEventListener("click", () => openArea(button.dataset.area));
for (const button of $("nav-pages").children) button.addEventListener("click", () => openPage(button.dataset.page));
renderNav();

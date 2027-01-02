"use strict";

// 書き出しの画面の出し方: タブ(画面を丸ごと)、右の欄、手前の窓。選んだ出し方は覚える
const kPlaces = [
  ["tab", "export.place.tab", "M2 5.5h12v7.5H2zM2 5.500V3h5v2.5"],
  ["side", "export.place.side", "M2 3h12v10H2zM10 3v10M11.5 6h1M11.5 8.5h1"],
  ["popup", "export.place.popup", "M2 3h12v10H2zM4.5 6h7v4.500h-7zM4.500 7.500h7"],
];
let exportPlace = load("exportPlace", "tab");
const exportFloats = () => exportPlace !== "tab";

function drawn(path) {
  const picture = svgElement("svg", { viewBox: "0 0 16 16" });
  picture.append(svgElement("path", { d: path }));
  return picture;
}

function placeButton(id, title, path, run) {
  const button = element("button");
  button.type = "button";
  button.id = id;
  button.title = t(title);
  button.setAttribute("aria-label", button.title);
  button.append(drawn(path));
  button.addEventListener("click", run);
  return button;
}

const exportBar = element("div");
exportBar.id = "export-bar";
const exportClose = placeButton("export-close", "export.close", "M4 4l8 8M12 4l-8 8", () => closeExportPane());
exportBar.append(...kPlaces.map(([place, title, path]) => placeButton(`export-place-${place}`, title, path, () => setExportPlace(place))), exportClose);
$("export-settings").prepend(exportBar);

const exportShade = element("div");
exportShade.id = "export-shade";
exportShade.addEventListener("click", () => closeExportPane());
$("export").before(exportShade);

function applyExportPlace() {
  $("export").dataset.place = exportPlace;
  exportShade.dataset.place = exportPlace;
  for (const [place] of kPlaces) $(`export-place-${place}`).setAttribute("aria-pressed", String(place === exportPlace));
  exportClose.hidden = !exportFloats();
}

// 右の欄と窓は、下の画面を残したまま出し入れする
function toggleExportPane() {
  if (!project) return;
  if (inEnv()) {
    openPage("edit");
    settleTurn();
    showExport(false);
  }
  showExport($("export").hidden);
  renderNav();
}

function closeExportPane() {
  if (document.body.classList.contains("exporting")) return;
  showExport(false);
  renderNav();
}

// 画面を切り替えた時: 右の欄は制作の画面の間は残し、窓は閉じる
function followExport(page) {
  if (!exportFloats()) return showExport(page === "export");
  if (!project || exportPlace === "popup" || areas.env.includes(page)) showExport(false);
}

function setExportPlace(place) {
  if (place === exportPlace || document.body.classList.contains("exporting")) return;
  showExport(false);
  if (currentPage === "export") {
    openPage("edit");
    settleTurn();
    showExport(false);
  }
  store("exportPlace", (exportPlace = place));
  applyExportPlace();
  openPage("export");
}

window.addEventListener("keydown", (event) => {
  if (event.key !== "Escape" || !exportFloats() || $("export").hidden) return;
  event.stopPropagation();
  closeExportPane();
}, true);

applyExportPlace();

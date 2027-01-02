"use strict";

// ---- フォルダのアイコンと色。小さな窓で選び、場所ごとに覚える ----
const kFolderIcons = {
  folder: "M2 4h4l1.500 1.500H14V13H2z",
  note: "M6 12V4l7-1.500V11M6 12a2 1.600 0 1 1-4 0a2 1.600 0 1 1 4 0M13 11a2 1.600 0 1 1-4 0a2 1.600 0 1 1 4 0",
  star: "M8 2l1.800 3.800 4.200.500-3.100 2.900.800 4.100L8 11.200l-3.700 2.100.800-4.100L2 6.300l4.200-.500z",
  heart: "M8 13.500C3.500 10.500 2 8.500 2 6a3 3 0 0 1 6-.800A3 3 0 0 1 14 6c0 2.500-1.500 4.500-6 7.500z",
  mic: "M6 3.500a2 2 0 0 1 4 0V8a2 2 0 0 1-4 0zM3.500 8a4.500 4.500 0 0 0 9 0M8 12.500v2",
  drum: "M2 6c0-1.400 2.700-2.500 6-2.500s6 1.100 6 2.500-2.700 2.500-6 2.500S2 7.400 2 6zM2 6v5c0 1.400 2.700 2.500 6 2.500s6-1.100 6-2.500V6",
  headphones: "M2.500 11V8a5.500 5.500 0 0 1 11 0v3M2.500 9.500h2.500v4H2.500zM11 9.500h2.500v4H11z",
  fire: "M8 14c-3 0-4.500-2-4.500-4.200C3.500 7 6.500 6 6.500 2c2.500 1.500 3 3.500 3 5 .800-.300 1.300-1 1.500-2 1 1.200 1.500 3 1.500 4.800C12.500 12 11 14 8 14z",
  moon: "M13.500 10A6 6 0 0 1 6 2.500a6 6 0 1 0 7.500 7.500z",
  check: "M2.500 8.500L6 12l7.500-8",
};
const kFolderColors = ["", "#ff6b6b", "#ffa24c", "#ffd84d", "#5fd38a", "#4fc8e8", "#6c8cff", "#b98cff", "#ff8cc8"];

const folderLooks = () => load("folderLooks", {});

function folderPicture(name, color) {
  const picture = drawn(kFolderIcons[name] ?? kFolderIcons.folder);
  picture.classList.add("folder-look");
  if (color) picture.style.color = color;
  return picture;
}

// 一覧の行のアイコンを、選んだものに差し替える
function paintFolder(row, path) {
  const look = folderLooks()[path];
  if (look) row.querySelector("svg")?.replaceWith(folderPicture(look.icon, look.color));
}

let lookWindow = null;

function closeFolderLook() {
  lookWindow?.remove();
  lookWindow = null;
}

// 外を押すか Esc で閉じる
window.addEventListener("keydown", (event) => {
  if (event.key !== "Escape" || !lookWindow) return;
  event.stopPropagation();
  closeFolderLook();
}, true);

function chooseFolderLook(path) {
  closeFolderLook();
  const look = { icon: "folder", color: "", ...folderLooks()[path] };
  const choices = (id, values, current, draw, pick) => {
    const group = element("div");
    group.id = id;
    group.append(...values.map((value) => {
      const button = element("button");
      button.type = "button";
      button.dataset.value = value;
      button.setAttribute("aria-pressed", String(value === current));
      button.append(draw(value));
      button.addEventListener("click", () => pick(value));
      return button;
    }));
    return group;
  };
  const keep = (change) => {
    Object.assign(look, change);
    const looks = folderLooks();
    if (look.icon === "folder" && !look.color) delete looks[path];
    else looks[path] = look;
    store("folderLooks", looks);
    renderFolder();
    chooseFolderLook(path);
  };
  const box = element("div");
  box.id = "folder-look";
  box.setAttribute("role", "dialog");
  box.append(
    element("h3", "", path.replace(/[\\/]+$/, "").split(/[\\/]/).pop()),
    choices("look-icons", Object.keys(kFolderIcons), look.icon, (name) => folderPicture(name, look.color), (icon) => keep({ icon })),
    choices("look-colors", kFolderColors, look.color, (color) => {
      const dot = element("i");
      if (color) dot.style.background = color;
      return dot;
    }, (color) => keep({ color })));
  lookWindow = element("div");
  lookWindow.id = "look-shade";
  lookWindow.append(box);
  lookWindow.addEventListener("pointerdown", (event) => { if (event.target === lookWindow) closeFolderLook(); });
  document.body.append(lookWindow);
}

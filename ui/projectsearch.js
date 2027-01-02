"use strict";

// ---- 最初の画面の検索: 今のフォルダとその下の曲を、打つそばから絞る ----
let projectIndex = null;  // { path, projects: [{ name, path, folder }] } 今のフォルダの下の曲
let searchedFolder = "";

const searchBox = element("label");
searchBox.id = "search";
const searchInput = element("input");
searchInput.id = "search-input";
searchInput.type = "text";
searchInput.autocomplete = "off";
searchInput.spellcheck = false;
searchInput.placeholder = t("start.search");
searchInput.setAttribute("aria-label", t("start.search"));
searchBox.append(drawn("M7 2.5a4.500 4.500 0 1 1 0 9a4.500 4.500 0 0 1 0-9zM10.300 10.300L14 14"), searchInput);
const browserHead = element("div");
browserHead.id = "browser-head";
$("crumbs").before(browserHead);
browserHead.append($("crumbs"), searchBox);

// 大文字と小文字、全角と半角は区別しない
const plain = (text) => text.normalize("NFKC").toLowerCase();

function showMatches() {
  const words = plain(searchInput.value).split(/\s+/).filter(Boolean);
  if (!words.length) return;
  const found = projectIndex?.path !== folder.path ? null : projectIndex.projects.filter((p) => {
    const name = plain(p.name.replace(/\.(dropa|cwp)$/i, ""));
    return words.every((word) => name.includes(word));
  });
  if (!found) return;  // 一覧が届くまで、今の表示のまま
  $("entries").replaceChildren(...found.map((p) => {
    const button = (/\.cwp$/i.test(p.name) ? cakewalkRow : projectRow)(p.name, p.path);
    if (p.folder) button.append(element("small", "", p.folder));
    return listItem(button);
  }));
  $("entries").classList.toggle("nothing", !found.length);
  window.markCut?.();
}

function clearSearch() {
  searchInput.value = "";
  $("entries").classList.remove("nothing");
  if (folder) renderFolder();
}

// フォルダの中身が届くたびに呼ぶ。移った先では空にし、同じ場所の更新なら探し直す
function keepSearch() {
  if (folder.path !== searchedFolder) searchInput.value = "";
  searchedFolder = folder.path;
  projectIndex = null;
  $("entries").classList.remove("nothing");
  if (searchInput.value.trim()) send({ type: "searchProjects" });
}

function receiveProjectIndex(data) {
  projectIndex = data;
  showMatches();
}

searchInput.addEventListener("focus", () => send({ type: "searchProjects" }));
searchInput.addEventListener("input", () => {
  if (!searchInput.value.trim()) return clearSearch();
  showMatches();
});
searchInput.addEventListener("keydown", (event) => {
  if (event.key === "Enter") $("entries").querySelector(".row")?.focus();
  if (event.key !== "Escape" || !searchInput.value) return;
  event.stopPropagation();
  clearSearch();
});

// ---- 新しいフォルダ: 一覧に行を足して、その場で名前を打つ ----
function newFolderRow() {
  if (searchInput.value) clearSearch();
  $("new-folder")?.remove();
  const input = element("input");
  input.autocomplete = "off";
  input.placeholder = t("start.newFolder.placeholder");
  input.setAttribute("aria-label", input.placeholder);
  const line = element("div", "row folder naming");
  line.append(icon("folder"), input);
  const item = listItem(line);
  item.id = "new-folder";
  input.addEventListener("input", () => input.classList.toggle("bad", !!input.value && badFileName(input.value)));
  input.addEventListener("blur", () => item.remove());
  input.addEventListener("keydown", (event) => {
    if (event.isComposing) return;  // 日本語の変換を決める Enter では作らない
    if (event.key === "Escape") return input.blur();
    if (event.key !== "Enter" || !input.value || badFileName(input.value)) return;
    send({ type: "newFolder", name: input.value });
    input.blur();
  });
  $("entries").prepend(item);
  item.scrollIntoView({ block: "nearest" });
  input.focus();
}

// ---- アドレス欄: 空いた所を押すと、パスをそのまま選んで写したり貼ったりできる ----
const addressInput = element("input");
addressInput.id = "address";
addressInput.autocomplete = "off";
addressInput.spellcheck = false;
addressInput.setAttribute("aria-label", t("start.address"));
addressInput.hidden = true;
$("crumbs").after(addressInput);
$("crumbs").title = t("start.address");

const showAddress = (editing) => {
  addressInput.hidden = !editing;
  $("crumbs").hidden = editing;
};

$("crumbs").addEventListener("click", (event) => {
  if (event.target !== $("crumbs") || !folder) return;
  addressInput.value = folder.path;
  addressInput.classList.remove("bad");
  showAddress(true);
  addressInput.focus();
  addressInput.select();
});
addressInput.addEventListener("blur", () => showAddress(false));
addressInput.addEventListener("input", () => addressInput.classList.remove("bad"));
addressInput.addEventListener("keydown", (event) => {
  if (event.isComposing) return;
  if (event.key === "Escape") return addressInput.blur();
  if (event.key !== "Enter") return;
  // エクスプローラーの「パスのコピー」は引用符が付くので外す。ドライブ名だけなら、その一番上
  const typed = addressInput.value.trim().replace(/^"(.*)"$/, "$1");
  const path = /^[a-z]:$/i.test(typed) ? `${typed}\\` : typed;
  if (!/^([a-z]:[\\/]|\\\\)/i.test(path)) return void addressInput.classList.add("bad");
  addressInput.blur();
  send({ type: "browse", path });
});

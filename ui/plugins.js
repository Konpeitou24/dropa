"use strict";

// VST3の管理: 見つかった一覧、探すフォルダ、お気に入り、非表示。中身の読み込みはまだしない
let pluginScan = null;  // { plugins, standard, missing }  調べ終わるまで null
let pluginFolders = load("pluginFolders", []);
let pluginFavorites = new Set(load("pluginFavorites", []));
let pluginHidden = new Set(load("pluginHidden", []));
let pluginTab = "all";

const pluginsOpen = () => !$("plugins").hidden;

function showPlugins(open) {
  $("plugins").hidden = !open;
  $("plugins-button").setAttribute("aria-expanded", String(open));
  document.body.classList.toggle("plugins-open", open);
  if (open) {
    showSettings(false);
    scanPlugins();
  }
}

function scanPlugins() {
  pluginScan = null;
  renderPlugins();
  send({ type: "scanPlugins", folders: pluginFolders });
}

function receivePlugins(data) {
  pluginScan = data;
  renderPlugins();
}

function addPluginFolder(path) {
  if (pluginFolders.includes(path) || pluginScan?.standard.includes(path)) return;
  store("pluginFolders", pluginFolders = [...pluginFolders, path]);
  scanPlugins();
}

function toggleMark(set, key, path) {
  if (!set.delete(path)) set.add(path);
  store(key, [...set]);
  renderPlugins();
}

function iconButton(className, iconName, label, run) {
  const button = element("button", className);
  button.title = t(label);
  button.setAttribute("aria-label", t(label));
  button.append(icon(iconName));
  button.addEventListener("click", run);
  return button;
}

function folderRow(path, standard) {
  const row = element("li", pluginScan?.missing.includes(path) ? "missing" : "");
  row.append(element("span", "path", path));
  if (pluginScan?.missing.includes(path)) row.append(element("small", "", t("plugins.missing")));
  if (standard) row.append(element("small", "", t("plugins.standard")));
  else row.append(iconButton("remove", "cross", "plugins.removeFolder", () => {
    store("pluginFolders", pluginFolders = pluginFolders.filter((p) => p !== path));
    scanPlugins();
  }));
  return row;
}

function pluginRow(plugin) {
  const row = element("li");
  const star = iconButton("star", "star", "plugins.star", () => toggleMark(pluginFavorites, "pluginFavorites", plugin.path));
  star.setAttribute("aria-pressed", String(pluginFavorites.has(plugin.path)));
  const what = element("span", "what");
  what.append(element("b", "", plugin.name), element("small", "", plugin.path));
  what.title = plugin.path;
  const hidden = pluginHidden.has(plugin.path);
  row.append(star, what, iconButton("hide", hidden ? "eye" : "eye-off", hidden ? "plugins.show" : "plugins.hide",
    () => toggleMark(pluginHidden, "pluginHidden", plugin.path)));
  return row;
}

function renderPlugins() {
  const all = pluginScan?.plugins ?? [];
  const groups = {
    all: all.filter((p) => !pluginHidden.has(p.path)),
    favorite: all.filter((p) => pluginFavorites.has(p.path) && !pluginHidden.has(p.path)),
    hidden: all.filter((p) => pluginHidden.has(p.path)),
  };
  for (const tab of $("plugins-tabs").children) {
    tab.setAttribute("aria-selected", String(tab.dataset.tab === pluginTab));
    tab.lastElementChild.textContent = pluginScan ? String(groups[tab.dataset.tab].length) : "";
  }
  $("plugin-folders").replaceChildren(
    ...(pluginScan?.standard ?? []).map((path) => folderRow(path, true)),
    ...pluginFolders.map((path) => folderRow(path, false)));
  const query = $("plugins-search").value.trim().toLowerCase();
  const shown = groups[pluginTab].filter((p) => p.name.toLowerCase().includes(query));
  $("plugin-list").replaceChildren(...shown.map(pluginRow));
  $("plugin-list").hidden = !shown.length;
  $("plugins-empty").hidden = !!shown.length;
  $("plugins-empty").textContent = t(!pluginScan ? "plugins.scanning" : all.length ? "plugins.noMatch" : "plugins.none");
}

$("plugins-button").addEventListener("click", () => showPlugins(!pluginsOpen()));
$("plugins-close").addEventListener("click", () => showPlugins(false));
$("plugins-rescan").addEventListener("click", scanPlugins);
$("plugins-add").addEventListener("click", () => send("window pickFolder"));
$("plugins-search").addEventListener("input", renderPlugins);
for (const tab of $("plugins-tabs").children) {
  tab.addEventListener("click", () => {
    pluginTab = tab.dataset.tab;
    renderPlugins();
  });
}

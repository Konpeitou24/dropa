"use strict";

// 音源の切り替え。トラックの行と鍵盤の上には、今の音源を出すボタンを1つだけ置く。
// 押すと下のパネルが一覧になる(ポップアップにしない。鍵盤を開いていなくても選べる)。
// 音源(音の出どころ)と、トラックの種類(楽器 / ドラムサンプラー)は分けて扱う
//   pitch: 選んだ時に鳴らして聴かせる高さ
const kSounds = [
  { key: "synth", icon: "sound", pitch: 60,
    is: (track) => !track.drum && !track.bass808, use: (track) => send({ type: "setBass808", id: track.id, bass808: false }) },
  { key: "808", icon: "bass", pitch: 36,
    is: (track) => !track.drum && !!track.bass808, use: (track) => send({ type: "setBass808", id: track.id, bass808: true }) },
  { key: "drum", icon: "drum", pitch: 36, kind: true,
    is: (track) => !!track.drum, use: (track) => setDrum(track, true) },
];
const soundOf = (track) => kSounds.find((sound) => sound.is(track)).key;

function chooseSound(trackId, key) {
  const track = trackOf(trackId), sound = kSounds.find((other) => other.key === key);
  if (!track || sound.is(track)) return;
  sound.use(track);
  audition(sound.pitch, track);  // C++ は届いた順に処理するので、切り替えた後の音で鳴る
}

// 今の音源を出すボタン
function soundSwitch(trackId) {
  const node = element("div", "sound-switch");
  const button = element("button");
  button.type = "button";
  button.addEventListener("click", () => toggleSources(node.track));
  node.append(button);
  node.track = trackId;
  return node;
}

function showSound(node, track) {
  node.track = track.id;
  const button = node.firstChild, key = soundOf(track);
  button.setAttribute("aria-expanded", String(sourceTrack === track.id));
  if (button.dataset.sound === key) return;
  button.dataset.sound = key;
  button.title = `${t("sound.tip")}: ${t(`sound.${key}`)}`;
  button.setAttribute("aria-label", button.title);
  button.replaceChildren(icon(kSounds.find((sound) => sound.key === key).icon), element("span", "", t(`sound.${key}`)));
}

// ---- 音源の一覧 ----
let sourceTrack = null;  // 一覧を出している相手のトラック。null は閉じている
let sourceFilter = "all";
const sourcesOpen = () => sourceTrack !== null;

function toggleSources(id) {
  if (sourceTrack === id) return closeSources();
  const wasClosed = !sourcesOpen();
  sourceTrack = id;
  selectTrack(id);
  if (rollOpen() && focus && focus.track !== id) moveFocus(id);
  $("editor").classList.add("choosing");
  $("sources").hidden = false;
  if (wasClosed) {
    $("sources-search").value = "";
    if (!pluginScan) send({ type: "scanPlugins", folders: pluginFolders });
    animate($("sources"), [{ opacity: 0, translate: "0 1.5rem" }, { opacity: 1, translate: "0 0" }], 160);
  }
  renderSources();
}

function closeSources() {
  if (!sourcesOpen()) return;
  sourceTrack = null;
  $("editor").classList.remove("choosing");
  $("sources").hidden = true;
  showSoundButtons();
}

function showSoundButtons() {
  for (const node of document.querySelectorAll(".sound-switch")) {
    const track = trackOf(node.track);
    if (track) showSound(node, track);
  }
}

// 一覧の1枚。お気に入りは環境のプラグインと同じ記録(内蔵は "builtin:…")
function sourceCard({ id, name, note, iconName, picked, run }) {
  const card = element("li", picked ? "picked" : "");
  const pick = element("button", "pick");
  pick.type = "button";
  pick.disabled = !run;
  pick.setAttribute("aria-pressed", String(!!picked));
  const text = element("span", "what");
  text.append(element("b", "", name), element("small", "", note));
  pick.append(icon(iconName), text);
  if (run) pick.addEventListener("click", run);
  const star = iconButton("star", "star", "plugins.star", () => {
    toggleMark(pluginFavorites, "pluginFavorites", id);
    renderSources();
  });
  star.setAttribute("aria-pressed", String(pluginFavorites.has(id)));
  card.append(pick, star);
  return card;
}

function renderSources() {
  if (!sourcesOpen()) return;
  const track = trackOf(sourceTrack);
  if (!track) return closeSources();
  showSoundButtons();
  $("sources-name").textContent = trackName(track);
  $("sources").dataset.color = (track.id - 1) % 6;
  for (const button of $("sources-kind").children) {
    button.setAttribute("aria-pressed", String((button.dataset.kind === "drum") === !!track.drum));
  }
  for (const button of $("sources-filter").children) {
    button.setAttribute("aria-pressed", String(button.dataset.filter === sourceFilter));
  }
  const query = $("sources-search").value.trim().toLowerCase();
  const fits = (id, name) => name.toLowerCase().includes(query) && (sourceFilter === "all" || pluginFavorites.has(id));
  const builtin = kSounds.filter((sound) => !sound.kind && fits(`builtin:${sound.key}`, t(`sound.${sound.key}`)))
    .map((sound) => sourceCard({ id: `builtin:${sound.key}`, name: t(`sound.${sound.key}`), note: t("sources.builtin"),
      iconName: sound.icon, picked: sound.is(track), run: () => chooseSound(track.id, sound.key) }));
  // VST3 は一覧に並べるだけ。読み込みは音の処理の側ができてから
  const plugins = (pluginScan?.plugins ?? []).filter((p) => !pluginHidden.has(p.path) && fits(p.path, p.name))
    .map((p) => sourceCard({ id: p.path, name: p.name, note: t("sources.notYet"), iconName: "panel" }));
  $("sources-list").replaceChildren(...builtin, ...plugins);
  const empty = !builtin.length && !plugins.length;
  $("sources-empty").hidden = !empty && !!pluginScan;
  $("sources-empty").textContent = t(!pluginScan ? "plugins.scanning" : "plugins.noMatch");
}

for (const button of $("sources-kind").children) {
  button.addEventListener("click", () => {
    const track = trackOf(sourceTrack);
    if (!track) return;
    if (button.dataset.kind === "drum") return chooseSound(track.id, "drum");
    if (track.drum) chooseSound(track.id, track.bass808 ? "808" : "synth");
  });
}
for (const button of $("sources-filter").children) {
  button.addEventListener("click", () => { sourceFilter = button.dataset.filter; renderSources(); });
}
$("sources-search").addEventListener("input", renderSources);
$("sources-close").addEventListener("click", closeSources);

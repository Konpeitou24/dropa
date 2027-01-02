"use strict";

// 音源とサンプラーの選択。トラックの行の右端と鍵盤の上に「音源」「サンプラー」の2つのボタンを置き、
// 押すと画面の右端にツリーが出る(鍵盤は隠さない。ポップアップにしない)。
//   category: 音源のツリーの分類。sampler: サンプラー側に出すもの。
//   retired: 新しくは選べない(前に作ったプロジェクトは、そのまま鳴らして表示する)
const kCategories = ["synth", "guitar", "keyboard", "bass", "drums", "other"];
const kSounds = [
  { key: "synth", icon: "sound", pitch: 60, category: "synth",
    is: (track) => !track.audio && !track.automation && !track.drum && !track.bass808 && !track.guitar && !track.plugin, use: (track) => send({ type: "setBass808", id: track.id, bass808: false }) },
  { key: "guitar", icon: "guitar", pitch: 52, category: "guitar",
    is: (track) => !!track.guitar, use: (track) => send({ type: "setGuitar", id: track.id }) },
  { key: "808", icon: "bass", retired: true,
    is: (track) => !track.drum && !!track.bass808 },
  { key: "drum", icon: "drum", art: "art-drum-sampler", pitch: 36, sampler: true,
    is: (track) => !!track.drum, use: (track) => setDrum(track, true) },
  { key: "automation", icon: "automation", art: "art-automation", automation: true, is: (track) => !!track.automation,
    use: (track) => send({ type: "setAutomationTrack", id: track.id }) },
  { key: "record", icon: "mic", art: "art-record", sampler: true, is: (track) => !!track.audio, use: (track) => send({ type: "setAudioTrack", id: track.id }) },
];
// VST3 を差したトラックは、内蔵の一覧には無い
const soundOf = (track) => kSounds.find((sound) => sound.is(track))
  ?? { key: "plugin", icon: "panel", name: track.plugin.name, pitch: 60 };

function chooseSound(trackId, key) {
  const track = trackOf(trackId), sound = kSounds.find((other) => other.key === key);
  if (!track || sound.is(track)) return;
  sound.use(track);
  if (sound.pitch) audition(sound.pitch, track);  // C++ は届いた順に処理するので、切り替えた後の音で鳴る
}

// 音源ボタンは1つ。今の音の絵を出し、何を選んでいるかはツールチップで分かる
function soundSwitch(trackId, withWindow = true) {
  const node = element("div", "sound-switch");
  node.withWindow = withWindow;  // 画面を開くボタンは、トラックの行にだけ置く
  const button = element("button");
  button.type = "button";
  button.addEventListener("click", () => toggleSources(node.track));
  node.append(button);
  node.track = trackId;
  return node;
}

function showSound(node, track) {
  node.track = track.id;
  const button = node.firstChild, sound = soundOf(track);
  button.setAttribute("aria-expanded", String(sourceTrack === track.id));
  const name = sound.name ?? t(`sound.${sound.key}`);
  button.classList.toggle("missing", !!track.plugin?.missing);
  showOpenButton(node, track);
  if (button.dataset.sound === sound.key && button.dataset.name === name) return;
  button.dataset.sound = sound.key;
  button.dataset.name = name;
  button.title = `${t("sources.sound")}: ${name}`;
  button.setAttribute("aria-label", button.title);
  button.replaceChildren(icon(sound.icon), element("span", "", t("sources.sound")));
}

// 画面を持つ音源(VST3 と内蔵のサンプラー・808)は、隣に画面を開くボタンを出す
const hasPanel = (track) => (track.plugin ? !track.plugin.missing : !!track.drum || !!track.bass808);
const panelShown = (track) => !track.plugin && !!bassPanel.shown && bassPanel.id === track.id;

function showOpenButton(node, track) {
  let open = node.querySelector(".sound-open");
  if (!node.withWindow || !hasPanel(track)) return open?.remove();
  if (!open) {
    open = iconButton("sound-open", "window", "sources.openPanel", () => openSoundPanel(node.track));
    open.type = "button";
    node.append(open);
  }
  open.setAttribute("aria-pressed", String(panelShown(track)));
}

// 内蔵の画面は、出ている時にもう一度押すと閉じる(VST3 の画面は自分の枠で閉じる)
function openSoundPanel(id) {
  const track = trackOf(id);
  if (!track) return;
  if (track.plugin) return send({ type: "openPlugin", id });
  if (panelShown(track)) return closeBassPanel();
  openBassPanel(id);
}

// ギターのつまみ: 走り・もたり と ストラムの速さ(0〜100%)
function guitarKnobs(track) {
  const box = element("div", "guitar-knobs");
  ["guitar.loose", "guitar.speed"].forEach((label, knob) => {
    const row = element("label");
    const input = element("input");
    input.type = "range";
    input.min = "0";
    input.max = "100";
    input.value = String(Math.round((track.knobsGuitar?.[knob] ?? 0.5) * 100));
    const value = element("output", "", `${input.value}%`);
    const paint = () => { input.style.setProperty("--at", `${input.value}%`); value.textContent = `${input.value}%`; };
    const tell = (commit) => send({ type: "setGuitarKnob", id: track.id, knob, value: Number(input.value) / 100, commit });
    input.addEventListener("input", () => { paint(); tell(false); });
    input.addEventListener("change", () => tell(true));
    paint();
    row.append(element("span", "", t(label)), input, value);
    box.append(row);
  });
  return box;
}

// ---- 右端のツリー ----
let sourceTrack = null;  // ツリーを出している相手のトラック。null は閉じている
let sourceMode = "sound";
let sourceFilter = "all";
const sourceFolded = new Set(load("sourceFolded", []));
const sourcesOpen = () => sourceTrack !== null;

// 開いた時は、そのトラックが今使っている側のタブを出す
function toggleSources(id) {
  if (sourceTrack === id) return closeSources();
  const wasClosed = !sourcesOpen();
  sourceTrack = id;
  pinnedRecent = [...recentPlugins];
  sourceMode = trackOf(id)?.automation ? "automation" : trackOf(id)?.drum || trackOf(id)?.audio ? "sampler" : "sound";
  selectTrack(id);
  if (rollOpen() && focus && focus.track !== id) moveFocus(id);
  $("sources").hidden = false;
  if (wasClosed) {
    $("sources-search").value = "";
    if (!pluginScan) send({ type: "scanPlugins", folders: pluginFolders });
    animate($("sources"), [{ opacity: 0, translate: "1.5rem 0" }, { opacity: 1, translate: "0 0" }], 140);
  }
  renderSources();
}

function closeSources() {
  if (!sourcesOpen()) return;
  sourceTrack = null;
  $("sources").hidden = true;
  showSoundButtons();
}

function showSoundButtons() {
  for (const node of document.querySelectorAll(".sound-switch")) {
    const track = trackOf(node.track);
    if (track) showSound(node, track);
  }
}

// 切り替えはダブルクリック(キーボードは Enter)。1回目は、狙った所に枠が付くだけ
let justChose = false;  // 次の描き直しで、切り替わった印を弾ませる
function onChoose(button, row, run) {
  button.addEventListener("click", (event) => {
    if (event.detail !== 0 && event.detail !== 2) {
      for (const other of $("sources-list").querySelectorAll(".aimed")) other.classList.remove("aimed");
      return row.classList.add("aimed");
    }
    row.classList.remove("aimed");
    justChose = !button.matches('[aria-pressed="true"]');
    run();
  });
}

// 今使っている物の印
function nowMark() {
  const mark = element("span", justChose ? "now pop" : "now");
  mark.append(icon("check"));
  justChose = false;
  return mark;
}

// ツリーの1行。お気に入りは環境のプラグインと同じ記録(内蔵は "builtin:…")
function sourceLeaf({ id, name, note, iconName, picked, run, open, missing }) {
  const leaf = element("li", picked ? "leaf picked" : "leaf");
  const pick = element("button", "pick");
  pick.type = "button";
  pick.disabled = !run;
  pick.title = note ? `${name} / ${note}` : name;
  pick.setAttribute("aria-pressed", String(!!picked));
  pick.append(icon(iconName), element("b", "", name), element("small"));
  if (run) onChoose(pick, leaf, run);
  else pick.querySelector("small").append(icon("lock"));
  leaf.classList.toggle("missing", !!missing);
  leaf.append(pick);
  if (picked) pick.querySelector("small").before(nowMark());
  if (open) leaf.append(iconButton("open-plugin", "window", "sources.openPanel", open));
  leaf.append(sourceStar(id));
  return leaf;
}

// サンプラー1台。空きが広いので、本体の絵をそのまま見出しにする
function samplerCard({ id, name, art, picked, run }) {
  const card = element("li", picked ? "sampler-card picked" : "sampler-card");
  const pick = element("button", "card-pick");
  pick.type = "button";
  pick.setAttribute("aria-pressed", String(!!picked));
  const picture = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  picture.setAttribute("viewBox", "0 0 240 150");
  picture.setAttribute("class", "art");
  const use = document.createElementNS("http://www.w3.org/2000/svg", "use");
  use.setAttribute("href", `#${art}`);
  picture.append(use);
  pick.append(picture, element("b", "", name));
  onChoose(pick, card, run);
  card.append(pick, sourceStar(id));
  if (picked) card.append(nowMark());
  if (picked && art !== "art-record" && art !== "art-automation") {  // 録音とオートメーションには、開く画面が無い
    const open = element("button", "card-open");
    open.type = "button";
    open.append(icon("window"), element("span", "", t("sources.openPanel")));
    open.addEventListener("click", () => { const id = sourceTrack; closeSources(); openBassPanel(id); });
    card.append(open);
  }
  return card;
}

function sourceStar(id) {
  const star = iconButton("star", "star", "plugins.star", () => {
    toggleMark(pluginFavorites, "pluginFavorites", id);
    renderSources();
  });
  star.setAttribute("aria-pressed", String(pluginFavorites.has(id)));
  return star;
}

// 分類1つ。開き閉じは覚える。探している間は、見つかったものを必ず開いて見せる
function sourceBranch(category, leaves, searching) {
  const branch = element("li", leaves.length ? "branch" : "branch empty");
  const open = leaves.length > 0 && (searching || !sourceFolded.has(category));
  const header = element("button", "fold");
  header.type = "button";
  header.dataset.category = category;
  header.disabled = !leaves.length;
  header.setAttribute("aria-expanded", String(open));
  header.append(icon("chevron"), element("b", "", t(`category.${category}`)), element("small", "", leaves.length ? String(leaves.length) : ""));
  header.addEventListener("click", () => {
    if (!sourceFolded.delete(category)) sourceFolded.add(category);
    store("sourceFolded", [...sourceFolded]);
    renderSources();
  });
  branch.append(header);
  if (open) {
    const list = element("ul");
    list.append(...leaves);
    branch.append(list);
  }
  return branch;
}

// 分類を名乗らない音源(サンプラーなど)は、名前で見当をつける
const kNameHints = [["bass", /bass/i], ["drums", /drum|groove|beat/i], ["keyboard", /piano|keys|organ|klimper/i], ["guitar", /guitar|strat|tele/i],
  ["synth", /synth|orchestra|vocal|pad/i]];
const categoryFor = (p) => (p.category !== "other" ? p.category : kNameHints.find(([, word]) => word.test(p.name))?.[0] ?? "other");

// 最近使った音源。開いている間は並びを変えない(押した行が逃げないように)
let recentPlugins = load("recentPlugins", []);
let pinnedRecent = [];
function rememberPlugin(path) {
  recentPlugins = [path, ...recentPlugins.filter((other) => other !== path)].slice(0, 4);
  store("recentPlugins", recentPlugins);
}

// 調べが済んだ VST3 の音源。曲で使っていて一覧に無い物(この PC に無いなど)も出す
function instrumentsFor(track) {
  const list = pluginScan?.instruments ?? [], used = track.plugin;
  if (!used || list.some((p) => p.path === used.path && p.classId === used.classId)) return list;
  return [...list, { path: used.path, classId: used.classId, name: used.name, vendor: "", category: "other" }];
}

function choosePlugin(trackId, plugin) {
  const track = trackOf(trackId);
  if (!track) return;
  const same = track.plugin?.path === plugin.path && track.plugin?.classId === plugin.classId;
  if (!same) send({ type: "setPlugin", id: trackId, path: plugin.path, classId: plugin.classId, name: plugin.name });
  rememberPlugin(plugin.path);
  send({ type: "openPlugin", id: trackId });  // 選んだら、そのまま音源の画面を出す
  if (!same) audition(60, track);
}

function renderSources() {
  if (!sourcesOpen()) return;
  const track = trackOf(sourceTrack);
  if (!track) return closeSources();
  showSoundButtons();
  const cards = sourceMode !== "sound";  // サンプラーとオートメーションは、札で並べる
  $("sources-name").textContent = trackName(track);
  for (const tab of $("sources-tabs").children) tab.setAttribute("aria-selected", String(tab.dataset.mode === sourceMode));
  $("sources").dataset.color = (track.id - 1) % 6;
  $("sources-tools").hidden = cards;
  for (const button of $("sources-filter").children) {
    button.setAttribute("aria-pressed", String(button.dataset.filter === sourceFilter));
  }
  const query = cards ? "" : $("sources-search").value.trim().toLowerCase();
  const favorites = !cards && sourceFilter === "favorite";
  const fits = (id, name) => name.toLowerCase().includes(query) && (!favorites || pluginFavorites.has(id));
  const builtin = (sound) => sourceLeaf({ id: `builtin:${sound.key}`, name: t(`sound.${sound.key}`), note: t("sources.builtin"),
    iconName: sound.icon, picked: sound.is(track), run: () => chooseSound(track.id, sound.key),
    open: sound.is(track) && hasPanel(track) ? () => { const id = track.id; closeSources(); openSoundPanel(id); } : null });
  const leavesOf = (category) => kSounds.filter((s) => s.category === category && fits(`builtin:${s.key}`, t(`sound.${s.key}`))).map((s) => guitarRow(builtin(s), s));

  // ギターのつまみは、選んでいる行のすぐ下に出す
  const guitarRow = (leaf, sound) => {
    if (sound.key === "guitar" && sound.is(track)) leaf.append(guitarKnobs(track));
    return leaf;
  };
  let nodes;
  if (cards) {
    nodes = kSounds.filter((s) => s[sourceMode]).map((s) => samplerCard({ id: `builtin:${s.key}`, name: t(`sound.${s.key}`),
      art: s.art, picked: s.is(track), run: () => chooseSound(track.id, s.key) }));
  } else {
    const plugins = instrumentsFor(track).filter((p) => !pluginHidden.has(p.path) && fits(p.path, p.name));
    const pluginLeaf = (p) => {
      const picked = track.plugin?.path === p.path && track.plugin?.classId === p.classId;
      const missing = picked && track.plugin.missing;
      return sourceLeaf({ id: p.path, name: p.name, note: p.vendor, iconName: "panel", picked, missing,
        run: () => choosePlugin(track.id, p),
        open: picked && !missing ? () => send({ type: "openPlugin", id: track.id }) : null });
    };
    // よく使う物(お気に入りと最近)は先頭へ。探している間は分類の中で見せる
    const searching = query !== "" || favorites;
    const often = (p) => !searching && (pluginFavorites.has(p.path) || pinnedRecent.includes(p.path));
    const top = plugins.filter(often);
    nodes = kCategories.map((category) => sourceBranch(category,
      [...leavesOf(category), ...plugins.filter((p) => !often(p) && categoryFor(p) === category).map(pluginLeaf)], searching));
    if (top.length) nodes.unshift(sourceBranch("often", top.map(pluginLeaf), false));
  }
  $("sources-list").replaceChildren(...nodes);
  $("sources-empty").hidden = cards || (!!pluginScan && !pluginScan.scanning);
  $("sources-empty").textContent = t("plugins.scanning");
}

for (const tab of $("sources-tabs").children) {
  tab.addEventListener("click", () => {
    sourceMode = tab.dataset.mode;
    renderSources();
  });
}
for (const button of $("sources-filter").children) {
  button.addEventListener("click", () => { sourceFilter = button.dataset.filter; renderSources(); });
}
// 他の場所を押したら閉じる。中ボタン(画面の移動)では閉じない
document.addEventListener("pointerdown", (event) => {
  if (!sourcesOpen() || event.button === 1 || !(event.target instanceof Element)) return;
  if (event.target.closest("#sources, .sound-switch")) return;
  closeSources();
  // 閉じるための左クリックで、ノートを置いてしまわない
  if (event.button === 0 && event.target.closest("#grid")) event.stopPropagation();
}, true);
$("sources-search").addEventListener("input", renderSources);
$("sources-close").addEventListener("click", closeSources);

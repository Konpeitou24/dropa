"use strict";

// 音源を選ぶ画面。音源が増えても、kSounds に1行足すだけで分類・検索・お気に入りに並ぶ。
//   category : 左の分類 / pitch : 選んだ時に鳴らして聴かせる高さ
const kSounds = [
  { key: "synth", category: "synth", icon: "sound", pitch: 60,
    is: (track) => !track.drum && !track.bass808, use: (track) => send({ type: "setBass808", id: track.id, bass808: false }) },
  { key: "808", category: "bass", icon: "bass", pitch: 36,
    is: (track) => !track.drum && !!track.bass808, use: (track) => send({ type: "setBass808", id: track.id, bass808: true }) },
  { key: "drum", category: "drum", icon: "drum", pitch: 36,
    is: (track) => !!track.drum, use: (track) => setDrum(track, true) },
];
const soundOf = (track) => kSounds.find((sound) => sound.is(track)).key;

const picker = { node: null, trackId: null, category: "all", chosen: null, favorites: new Set(load("favoriteSounds", [])) };

function closeSoundPicker() {
  picker.node?.remove();
  picker.node = null;
}

// 選んだ音源の音を聴かせる。C++ は届いた順に処理するので、切り替えの直後に頼める
function auditionSound(sound, track) {
  if (!previewOn || !window.AudioContext) return;
  if (sound.key === "synth") return playTone(sound.pitch, track);
  const key = sound.key === "808" ? bassKey(track, sound.pitch) : track.pads?.[sound.pitch]?.[0] ?? `builtin-${sound.pitch}`;
  if (padBuffers.has(key)) return playPad(padBuffers.get(key), track);
  wantedPad = key;
  send({ type: "padAudio", id: track.id, pitch: sound.pitch, key });
}

function chooseSound(sound) {
  const track = trackOf(picker.trackId);
  if (!track) return closeSoundPicker();
  if ((picker.chosen ?? soundOf(track)) !== sound.key) sound.use(track);
  picker.chosen = sound.key;  // 曲の状態が返る前でも、印はすぐ移す
  auditionSound(sound, track);
  showSounds();
}

function soundCard(sound) {
  const card = element("div", "sound-card");
  card.classList.toggle("chosen", sound.key === picker.chosen);
  const main = element("button", "sound-main");
  main.type = "button";
  main.dataset.sound = sound.key;
  const text = element("span", "sound-text");
  text.append(element("b", null, t(`sound.${sound.key}`)), element("small", null, t(`sound.${sound.key}.about`)));
  main.append(icon(sound.icon), text);
  main.addEventListener("click", () => chooseSound(sound));
  const star = element("button", "sound-star");
  star.type = "button";
  star.title = t("sound.favorite");
  star.setAttribute("aria-pressed", String(picker.favorites.has(sound.key)));
  star.append(icon("star"));
  star.addEventListener("click", () => {
    if (!picker.favorites.delete(sound.key)) picker.favorites.add(sound.key);
    store("favoriteSounds", [...picker.favorites]);
    showSounds();
  });
  card.append(main, star);
  return card;
}

function showSounds() {
  const words = picker.node.querySelector("input").value.trim().toLowerCase();
  const inCategory = (sound, category) => category === "all" || (category === "favorite" ? picker.favorites.has(sound.key) : sound.category === category);
  const found = kSounds.filter((sound) => inCategory(sound, picker.category)
    && `${t(`sound.${sound.key}`)} ${t(`sound.${sound.key}.about`)}`.toLowerCase().includes(words));
  picker.node.querySelector(".sound-list").replaceChildren(...(found.length ? found.map(soundCard) : [element("p", "sound-none", t("sound.none"))]));
  for (const tab of picker.node.querySelectorAll(".sound-tabs button")) {
    tab.setAttribute("aria-selected", String(tab.dataset.category === picker.category));
    tab.querySelector("small").textContent = kSounds.filter((sound) => inCategory(sound, tab.dataset.category)).length;
  }
}

function openSoundPicker(trackId) {
  const track = trackOf(trackId);
  if (!track) return;
  closeSoundPicker();
  Object.assign(picker, { trackId, category: "all", chosen: soundOf(track) });
  const node = picker.node = element("div", null);
  node.id = "sound-picker";
  const box = element("div", "sound-box");
  box.setAttribute("role", "dialog");
  box.setAttribute("aria-label", t("sound.title"));
  const head = element("header", "sound-head");
  const search = element("input", "sound-search");
  search.placeholder = t("sound.search");
  search.addEventListener("input", showSounds);
  const close = element("button", "sound-close");
  close.type = "button";
  close.title = t("sound.close");
  close.append(icon("cross"));
  close.addEventListener("click", closeSoundPicker);
  head.append(element("b", null, t("sound.title")), element("span", "sound-track", trackName(track)), search, close);
  const tabs = element("nav", "sound-tabs");
  const categories = ["all", "favorite", ...new Set(kSounds.map((sound) => sound.category))];
  tabs.append(...categories.map((category) => {
    const tab = element("button", null);
    tab.type = "button";
    tab.dataset.category = category;
    tab.append(element("span", null, t(`sound.category.${category}`)), element("small"));
    tab.addEventListener("click", () => { picker.category = category; showSounds(); });
    return tab;
  }));
  box.append(head, tabs, element("div", "sound-list"));
  node.append(box);
  node.addEventListener("pointerdown", (event) => { if (event.target === node) closeSoundPicker(); });
  document.body.append(node);
  showSounds();
  search.focus();
}

// 開いている間のキーは、曲の操作にしない(カードを作り直すと選択が外れるので、ウィンドウで受ける)
addEventListener("keydown", (event) => {
  if (!picker.node) return;
  event.stopImmediatePropagation();
  if (event.key === "Escape" && !event.isComposing) closeSoundPicker();
}, true);

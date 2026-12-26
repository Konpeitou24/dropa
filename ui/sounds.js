"use strict";

// 音源の切り替え。画面を開かず、各トラックと鍵盤の上に並んだボタンを1回押すだけ。
// ここに並べるのは内蔵の音源だけ(音声の素材とプラグインは種類が違うので、混ぜずに別の場所にする)
//   group が変わる所に区切りを入れる / pitch: 選んだ時に鳴らして聴かせる高さ
const kSounds = [
  { key: "synth", group: "pitched", icon: "sound", pitch: 60,
    is: (track) => !track.drum && !track.bass808, use: (track) => send({ type: "setBass808", id: track.id, bass808: false }) },
  { key: "808", group: "pitched", icon: "bass", pitch: 36,
    is: (track) => !track.drum && !!track.bass808, use: (track) => send({ type: "setBass808", id: track.id, bass808: true }) },
  { key: "drum", group: "drum", icon: "drum", pitch: 36,
    is: (track) => !!track.drum, use: (track) => setDrum(track, true) },
];
const soundOf = (track) => kSounds.find((sound) => sound.is(track)).key;

function chooseSound(trackId, key) {
  const track = trackOf(trackId), sound = kSounds.find((other) => other.key === key);
  if (!track || sound.is(track)) return;
  sound.use(track);
  audition(sound.pitch, track);  // C++ は届いた順に処理するので、切り替えた後の音で鳴る
}

// 並んだボタン。狭くて1つしか見えない時は、押すたびに次の音源へ替わる
function soundSwitch(trackId, labels = false) {
  const node = element("div", "sound-switch");
  node.setAttribute("role", "group");
  node.setAttribute("aria-label", t("sound.tip"));
  node.append(...kSounds.map((sound, i) => {
    const button = element("button", i && kSounds[i - 1].group !== sound.group ? "apart" : "");
    button.type = "button";
    button.dataset.sound = sound.key;
    button.title = t(`sound.${sound.key}`);
    button.setAttribute("aria-label", button.title);
    button.append(icon(sound.icon));
    if (labels) button.append(element("span", "", t(`sound.${sound.key}`)));
    button.addEventListener("click", () => {
      const single = [...node.children].filter((other) => other.offsetWidth).length === 1;
      const next = kSounds[(i + 1) % kSounds.length].key;
      chooseSound(node.track, single && button.getAttribute("aria-pressed") === "true" ? next : sound.key);
    });
    return button;
  }));
  node.track = trackId;
  return node;
}

function showSound(node, track) {
  node.track = track.id;
  for (const button of node.children) button.setAttribute("aria-pressed", String(button.dataset.sound === soundOf(track)));
}

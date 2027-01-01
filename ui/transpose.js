"use strict";

// 移調。打ち込んだ音はそのまま残し、鳴らす時と画面に出す時だけずらす
// 画面では実際に鳴る高さに出し、鍵盤の形と白黒もそのキーに合わせて移す(白 = そのキーの音)
const kTonicNames = ["C", "D♭", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"];
// 同じ並びの平行調(短調)の名前
const kMinorNames = ["Am", "B♭m", "Bm", "Cm", "C♯m", "Dm", "D♯m", "Em", "Fm", "F♯m", "Gm", "G♯m"];
const kMaxShift = 11;
let shiftDraft = null;  // 引いている間の下書き [[拍, 半音], ...]

const mod12 = (value) => ((value % 12) + 12) % 12;
const shiftList = () => shiftDraft ?? project?.transpose ?? [];
const shiftAt = (beat, list = shiftList()) => list.reduce((value, [at, semi]) => (at <= beat ? semi : value), 0);
const shiftOf = (track, beat) => (track?.drum ? 0 : shiftAt(beat));
// 打ち込んだ高さから、盤に出して鳴らす高さまでの量
// ギターは高さの帯に役目があるので、移調しても打ち込んだ高さのまま見せる
const viewShift = (track, beat) => (track?.guitar ? 0 : shiftOf(track, beat));
const rollNotes = (track) => (track.drum || track.guitar || !shiftList().length ? track.notes
  : track.notes.map(([p, ...rest]) => [p + shiftAt(rest[0]), ...rest]));


// bar から先の移調を value にする(次の切り替わりまで)。前と同じになる切り替わりは消える
function withShift(list, bar, value) {
  const all = [...list.filter(([at]) => at !== bar), [bar, value]].sort((a, b) => a[0] - b[0]);
  return all.filter(([, semi], i) => semi !== (i ? all[i - 1][1] : 0));
}

function commitShift(list) {
  shiftDraft = null;
  if (JSON.stringify(list) !== JSON.stringify(project.transpose ?? [])) {
    project.transpose = list;
    send({ type: "setTranspose", list });
  }
  showShift();
}

// 移調の段は、目盛りのすぐ下にあって触り間違えやすいので、たためる
let keyRowOpen = load("keyRow", true);
function showKeyRow() {
  $("key-row").hidden = !keyRowOpen;
  $("key-toggle").setAttribute("aria-pressed", String(keyRowOpen));
  $("key-toggle").classList.toggle("has-shift", shiftList().length > 0);  // たたんでいても、移調があると分かる
  if (!keyRowOpen) $("key-pop")?.setAttribute("hidden", "");
}
$("key-toggle").addEventListener("click", () => {
  keyRowOpen = !keyRowOpen;
  store("keyRow", keyRowOpen);
  showKeyRow();
  if (keyRowOpen) renderKeyLane();
});

// 移調の行と、開いている鍵盤をいっしょに描き直す
function showShift() {
  renderKeyLane();
  if (rollOpen() && focus) renderRoll();
}

// ---- キー名の書き方(設定で選ぶ) ----
let keyStyle = load("keyStyle", "major");  // major: C / both: C|Am / minor: Am
const keyName = (semi) => {
  const major = kTonicNames[mod12(semi)], minor = kMinorNames[mod12(semi)];
  return keyStyle === "minor" ? minor : keyStyle === "both" ? `${major}|${minor}` : major;
};
function showKeyStyle() {
  for (const button of document.querySelectorAll("#settings [data-key-style]")) {
    button.setAttribute("aria-pressed", String(button.dataset.keyStyle === keyStyle));
  }
}
for (const button of document.querySelectorAll("#settings [data-key-style]")) {
  button.addEventListener("click", () => {
    keyStyle = button.dataset.keyStyle;
    store("keyStyle", keyStyle);
    showKeyStyle();
    window.renderKeyLane?.();
  });
}
showKeyStyle();

// ---- 主音の色分け ----
const kTonicDefault = { on: true, hue: 220, sat: 8 };
let tonic = { ...kTonicDefault, ...load("tonic", {}) };

function showTonic() {
  const root = document.documentElement;
  root.style.setProperty("--tonic", `hsl(${tonic.hue} ${tonic.sat}% 72%)`);
  root.dataset.tonic = tonic.on ? "on" : "off";
  $("tonic-on").setAttribute("aria-pressed", String(tonic.on));
  $("tonic-hue").value = tonic.hue;
  $("tonic-sat").value = tonic.sat;
  $("tonic-sat").style.setProperty("--end", `hsl(${tonic.hue} 90% 65%)`);
}
function setTonic(change) {
  tonic = { ...tonic, ...change };
  store("tonic", tonic);
  showTonic();
}
$("tonic-on").addEventListener("click", () => setTonic({ on: !tonic.on }));
$("tonic-hue").addEventListener("input", () => setTonic({ hue: Number($("tonic-hue").value), sat: Math.max(tonic.sat, 45) }));
$("tonic-sat").addEventListener("input", () => setTonic({ sat: Number($("tonic-sat").value) }));
$("tonic-reset").addEventListener("click", () => setTonic(kTonicDefault));
showTonic();

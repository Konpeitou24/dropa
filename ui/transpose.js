"use strict";

// 移調。打ち込んだ音はそのまま残し、鳴らす時と画面に出す時だけずらす。見え方は2通り(設定で切り替える)
//   follow: 音は実際の高さに出て、鍵盤の白黒がキーに合わせてずれる(白 = そのキーの音)
//   piano:  電子ピアノの移調と同じ。鍵盤と音の位置はそのままで、鳴る高さだけが移る
const kTonicNames = ["C", "D♭", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"];
const kMaxShift = 11;
let shiftDraft = null;  // 引いている間の下書き [[拍, 半音], ...]

const mod12 = (value) => ((value % 12) + 12) % 12;
const shiftList = () => shiftDraft ?? project?.transpose ?? [];
const shiftAt = (beat, list = shiftList()) => list.reduce((value, [at, semi]) => (at <= beat ? semi : value), 0);
const shiftOf = (track, beat) => (track?.drum ? 0 : shiftAt(beat));
let keyMode = load("keyMode", "follow");
// 盤の上でずらして見せる量と、盤の高さから実際に鳴る高さまでの量
const viewShift = (track, beat) => (keyMode === "piano" ? 0 : shiftOf(track, beat));
const soundShift = (track, beat) => shiftOf(track, beat) - viewShift(track, beat);
// 盤に出す高さに直したノート
const rollNotes = (track) => (track.drum || keyMode === "piano" || !shiftList().length ? track.notes
  : track.notes.map(([p, s, l, c]) => [p + shiftAt(s), s, l, c]));

function showKeyMode() {
  for (const button of document.querySelectorAll("#settings [data-key-mode]")) {
    button.setAttribute("aria-pressed", String(button.dataset.keyMode === keyMode));
  }
}
function setKeyMode(mode) {
  keyMode = mode;
  store("keyMode", mode);
  showKeyMode();
  if (rollOpen() && focus) renderRoll();
}
for (const button of document.querySelectorAll("#settings [data-key-mode]")) {
  button.addEventListener("click", () => setKeyMode(button.dataset.keyMode));
}
showKeyMode();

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

// 移調の行と、開いている鍵盤をいっしょに描き直す
function showShift() {
  renderKeyLane();
  if (rollOpen() && focus) renderRoll();
}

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

"use strict";
// ギターのコードの欄(C2〜B3)。開いている間は指板の段に音を1つずつ積み、奏法の指示の段はその下に貼り付く。
// 畳むと「1段 = 1コード」になり、段の音は [段の番号, 始まり, 長さ, 印, 強さ, 押さえ方, 元の構成音] で持つ
const kChordRow = 1200;  // 段の番号 = kChordRow + 種類(kChords の番号)* 12 + 根音
let chordsFolded = load("guitarFold", false);
let guitarTab = "play";  // play: コードと奏法 / melody: ふつうのピアノロール

const isChordRow = (pitch) => pitch >= kChordRow;
const kindOfRow = (pitch) => Math.floor((pitch - kChordRow) / 12);
const chordRowsOn = () => !!rollTrack()?.guitar && guitarTab === "play";
const inChordBand = (pitch) => pitch >= 36 && pitch < 60;
// 奏法の段と分ける、上のコードの欄
const inChordArea = (pitch) => isChordRow(pitch) || (chordRowsOn() && inChordBand(pitch));
const keyShift = () => (((shiftAt(focus.from) % 12) + 12) % 12);
const chordLabel = (pitch) => noteNames(keyShift())[(pitch + keyShift()) % 12] + (kChords[kindOfRow(pitch)]?.[0] ?? "");

// 置いてある段の音の名前。音を積んで作ったコードは、分数コードやテンションまで読んだ名前
function chordTitle([pitch, , , , , , was]) {
  if (was?.[0] !== pitch) return chordLabel(pitch);
  return chordName(was[3].map((n) => n[0] + keyShift()), null, keyShift()) || chordLabel(pitch);
}

// その段の番号の構成音。低い順。根音がいちばん下
function chordTones(pitch) {
  const root = pitch % 12;
  return (kChords[kindOfRow(pitch)]?.[1] ?? [0]).map((step) => (36 + root + step > 59 ? 24 : 36) + root + step).sort((a, b) => a - b);
}

// 構成音から段の番号を読む。読めない重なりは、いちばん低い音を根音にした「そのほか」
function chordPitch(pitches) {
  const bass = Math.min(...pitches) % 12;
  const found = readChord(new Set(pitches.map((p) => p % 12)), bass, 0, kPlainNames);
  const kind = found ? kChords.findIndex((c) => c[0] === found.suffix) : kChords.length;
  return kChordRow + kind * 12 + (found ? found.root : bass);
}

// 構成音を、同じ所から始まる分ごとに1つの段の音にまとめる
function toRows(list) {
  if (!chordRowsOn() || !chordsFolded) return list;
  const out = [], starts = new Map();
  for (const note of list) {
    if (!inChordBand(note[0])) out.push(note);
    else if (starts.has(note[1])) starts.get(note[1]).push(note);
    else starts.set(note[1], [note]);
  }
  for (const [start, tones] of starts) {
    tones.sort((a, b) => a[0] - b[0]);
    const pitch = chordPitch(tones.map((n) => n[0])), length = Math.max(...tones.map((n) => n[2]));
    const [, , , mark, velocity, position] = tones[0];
    out.push([pitch, start, length, mark ?? 0, velocity, position ?? 0, [pitch, length, velocity, tones.map((n) => [...n])]]);
  }
  return out.sort((a, b) => a[1] - b[1]);
}

// 段の音を構成音に戻す。長さと強さを変えていなければ、打ち込んであったまま
function fromRows(list) {
  return list.flatMap((note) => {
    const [, start, length, , velocity, , was] = note;
    if (!isChordRow(note[0])) return [note];
    return was[3].map(([p, , l, m, v, x]) => [p, start, was[1] === length ? l : length, m ?? 0, was[2] === velocity ? v : velocity, ...(x ? [x] : [])]);
  });
}

const chordRowKey = (pitch) => (isChordRow(pitch) ? kChordRow : pitch);

// ---- 奏法の段を下に貼り付ける ----
// ずらす量(0以下)。コードの欄が4段も残らないほど低い時は、貼り付けずに一緒に流す
function pinGuitar() {
  const scroller = $("roll-scroll");
  let pin = 0;
  if (chordRowsOn() && !chordsFolded) {
    const row = $("rows").firstElementChild?.getBoundingClientRect().height ?? 0;
    if (scroller.clientHeight >= (kHandRows.length + 4) * row) {
      pin = Math.min(0, scroller.scrollTop + scroller.clientHeight - scroller.scrollHeight);
    }
  }
  scroller.style.setProperty("--pin", `${pin}px`);
}
const pinOffset = () => parseFloat($("roll-scroll").style.getPropertyValue("--pin")) || 0;
// 貼り付いた段の下に隠れている音(範囲選択で拾わない)
const underPinned = (node) => node.classList.contains("under") && pinOffset() < 0
  && node.getBoundingClientRect().top >= $("rows").querySelector(".pinned").getBoundingClientRect().top;

// 置いてあるコードの音の高さ(無ければ真ん中)が、貼り付いた段より上の真ん中に来るスクロール位置
function guitarScroll(scroller) {
  if (chordsFolded) return 0;
  const tones = notes.filter((n) => inChordBand(n[0]));
  const middle = tones.length ? Math.round(tones.reduce((sum, n) => sum + n[0], 0) / tones.length) : 48;
  const row = scroller.scrollHeight / rowCount();
  return (rowOf(middle) + 0.5) * row - Math.max(4 * row, scroller.clientHeight - kHandRows.length * row) / 2;
}

// 一度に1つしか効かない組。畳んだコード、半音と全音、弦や奏法は同じ段どうし(切り替えは下で扱う)
const kSwitches = [[27, 25], [34, 32, 30]];  // 弾き方(指定が無ければピック)、ミュート(無ければ解放)
function laneOf(pitch) {
  if (isChordRow(pitch)) return "chord";
  if (pitch === 17 || pitch === 16) return "bend";
  return pitch < 36 && !kSwitches.some((keys) => keys.includes(pitch)) ? pitch : null;
}

// 重なった指示と、何も変えない切り替えは記録しない。触ったものを残す
function settleGuitar() {
  const touched = (n) => selection.has(keyOf(n));
  for (const kept of notes.filter((n) => laneOf(n[0]) !== null && touched(n))) {
    for (let i = notes.length - 1; i >= 0; i--) {
      const other = notes[i];
      if (other === kept || laneOf(other[0]) !== laneOf(kept[0]) || touched(other)) continue;
      if (other[1] >= kept[1] && other[1] < kept[1] + kept[2]) notes.splice(i, 1);
      else if (other[1] < kept[1] && other[1] + other[2] > kept[1]) other[2] = kept[1] - other[1];
    }
  }
  for (const keys of kSwitches) {
    const before = rollTrack().notes.filter((n) => keys.includes(n[0]) && n[1] < focus.from).sort((a, b) => a[1] - b[1]);
    let state = before.at(-1)?.[0] ?? keys[0];
    const list = notes.filter((n) => keys.includes(n[0])).sort((a, b) => a[1] - b[1] || touched(b) - touched(a));
    let at = -1;
    for (const note of list) {
      if (Math.abs(note[1] - at) < 1e-6 || note[0] === state) { notes.splice(notes.indexOf(note), 1); continue; }
      [state, at] = [note[0], note[1]];
    }
  }
}

// ---- タイトルの帯のタブ ----
const guitarTabs = element("span");
guitarTabs.id = "guitar-tabs";
for (const name of ["play", "melody"]) {
  const button = element("button", "", t(`guitar.tab.${name}`));
  button.type = "button";
  button.dataset.tab = name;
  button.addEventListener("click", () => showGuitarTab(name));
  guitarTabs.append(button);
}

function showGuitarTab(name) {
  if (name === guitarTab) return;
  guitarTab = name;
  selection.clear();
  renderRoll();
  const scroller = $("roll-scroll");
  scroller.scrollTop = name === "play" ? guitarScroll(scroller) : ((rowOf(67) + 0.5) / rowCount()) * scroller.scrollHeight - scroller.clientHeight / 2;
  pinGuitar();
}

function toggleChords() {
  chordsFolded = !chordsFolded;
  store("guitarFold", chordsFolded);
  selection.clear();
  renderRoll();
  $("roll-scroll").scrollTop = guitarScroll($("roll-scroll"));
  pinGuitar();
}

$("tech-tools").before(guitarTabs);
$("roll-scroll").addEventListener("scroll", pinGuitar, { passive: true });
for (const node of [$("roll-scroll"), $("grid")]) new ResizeObserver(pinGuitar).observe(node);

function showGuitarTabs(track) {
  guitarTabs.hidden = !track?.guitar;
  for (const button of guitarTabs.children) button.setAttribute("aria-pressed", String(button.dataset.tab === guitarTab));
}

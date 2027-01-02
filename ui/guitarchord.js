"use strict";
// ギターのコードの欄。盤の上では「1段 = 1コード」、中身は C2〜B3 に重ねた構成音のまま(src/core/GuitarPlay.h)。
// 段の音は [段の番号, 始まり, 長さ, 印, 強さ, 押さえ方, 元の構成音] で持ち、送る時に構成音へ戻す
const kChordRow = 1200;  // 段の番号 = kChordRow + 種類(kChords の番号)* 12 + 根音
const kScale = [0, 2, 4, 5, 7, 9, 11];
const kScaleKinds = [0, 1, 1, 0, 0, 1, 6];  // キーの7つのコード: C Dm Em F G Am Bdim
const kBeatsPerChord = 4;
let chordsFolded = load("guitarFold", false);
let guitarTab = "play";  // play: コードと弦 / chord・melody: 音を1つずつ打つ、ふつうのピアノロール

const isChordRow = (pitch) => pitch >= kChordRow;
const kindOfRow = (pitch) => Math.floor((pitch - kChordRow) / 12);
const chordRowsOn = () => !!rollTrack()?.guitar && guitarTab === "play";
const inChordBand = (pitch) => pitch >= 36 && pitch < 60;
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
  if (!chordRowsOn()) return list;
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

// 段の音を構成音に戻す。種類と高さを変えていなければ、打ち込んであった重ね方のまま
function fromRows(list) {
  return list.flatMap((note) => {
    const [pitch, start, length, mark, velocity, position, was] = note;
    if (!isChordRow(pitch)) return [note];
    if (was && was[0] === pitch) {
      return was[3].map(([p, , l, m, v, x]) => [p, start, was[1] === length ? l : length, m ?? 0, was[2] === velocity ? v : velocity, ...(x ? [x] : [])]);
    }
    return chordTones(pitch).map((p, i) => [p, start, length, mark, velocity, ...(i === 0 && position ? [position] : [])]);
  });
}

// 段の並び。キーの7コードと、打ち込まれているほかの根音。高いものが上
function chordRows(track) {
  if (chordsFolded) return [kChordRow];
  const roots = new Set(kScale), starts = new Map();
  for (const [pitch, start] of track.notes) {
    if (inChordBand(pitch)) starts.set(start, [...(starts.get(start) ?? []), pitch]);
  }
  for (const pitches of starts.values()) roots.add(chordPitch(pitches) % 12);
  return [...roots].sort((a, b) => b - a).map((root) => kChordRow + root);
}

const chordRowKey = (pitch) => (isChordRow(pitch) ? kChordRow + (chordsFolded ? 0 : pitch % 12) : pitch);

// 置いたり別の段へ動かしたりした時は、キーに合った種類になる
function newPitch(row) {
  if (!isChordRow(row)) return row;
  const degree = kScale.indexOf(row % 12);
  return kChordRow + (degree < 0 ? 0 : kScaleKinds[degree]) * 12 + (row % 12);
}

// 置いた直後の長さ: 1小節。次のコードや範囲の終わりの手前まで
const chordLength = (start) => Math.min(kBeatsPerChord, rollLength() - start,
  ...notes.filter((n) => isChordRow(n[0]) && n[1] > start).map((n) => n[1] - start));

// 一度に1つしか効かない組。コード、半音と全音、弦や奏法は同じ段どうし(切り替えは下で扱う)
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

// ---- タイトルの帯のタブと、その下のコードの種類の段 ----
const toolButton = (text, run) => {
  const button = element("button", "", text);
  button.type = "button";
  button.addEventListener("click", run);
  return button;
};
const guitarTabs = element("span");
guitarTabs.id = "guitar-tabs";
for (const name of ["play", "chord", "melody"]) {
  const button = toolButton(t(`guitar.tab.${name}`), () => showGuitarTab(name));
  button.dataset.tab = name;
  guitarTabs.append(button);
}
const chordTools = element("div");
chordTools.id = "chord-tools";

function showGuitarTab(name) {
  if (name === guitarTab) return;
  guitarTab = name;
  selection.clear();
  renderRoll();
  const scroller = $("roll-scroll");
  // 段が縦に長いタブは、置いてある音の高さ(無ければ真ん中)へ寄せる
    const tones = notes.filter((n) => n[0] >= 36 && n[0] <= 59);
    const middle = name === "melody" ? 67 : tones.length ? Math.round(tones.reduce((sum, n) => sum + n[0], 0) / tones.length) : 48;
    scroller.scrollTop = name === "play" ? 0 : ((rowOf(middle) + 0.5) / rowCount()) * scroller.scrollHeight - scroller.clientHeight / 2;
}

function toggleChords() {
  chordsFolded = !chordsFolded;
  store("guitarFold", chordsFolded);
  renderRoll();
}

// 選んだコードの種類を替える(shift は根音を半音ずらす)
function changeChords(kind, shift = 0) {
  const picked = selectedNotes().filter((n) => isChordRow(n[0]));
  if (!picked.length) return;
  for (const note of picked) note[0] = kChordRow + (kind ?? kindOfRow(note[0])) * 12 + ((note[0] + shift + 12) % 12);
  selection = new Set(picked.map(keyOf));
  sendNotes();
  renderRoll();
}

const kKindButtons = 6;  // よく使う M m 7 M7 m7 sus4 だけ。ほかは「コード」の段に音を積んで作る
chordTools.append(toolButton("♭", () => changeChords(null, -1)), toolButton("♯", () => changeChords(null, 1)),
  ...kChords.slice(0, kKindButtons).map(([suffix], kind) => {
    const button = toolButton(suffix || "M", () => changeChords(kind));
    button.dataset.kind = kind;
    return button;
  }));
$("tech-tools").before(guitarTabs);
$("positions").before(chordTools);

function showChordTools(track) {
  guitarTabs.hidden = !track?.guitar;
  for (const button of guitarTabs.children) button.setAttribute("aria-pressed", String(button.dataset.tab === guitarTab));
  const picked = track && chordRowsOn() ? selectedNotes().filter((n) => isChordRow(n[0])) : [];
  chordTools.hidden = !track || !chordRowsOn();
  for (const button of chordTools.children) button.disabled = !picked.length;
  for (const button of chordTools.querySelectorAll("[data-kind]")) {
    button.setAttribute("aria-pressed", String(picked.length > 0 && picked.every((n) => kindOfRow(n[0]) === Number(button.dataset.kind))));
  }
}

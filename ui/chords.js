"use strict";

// 和音名の予想。表示中のトラックと、薄く重ねたトラックの音から判断する
const kNoteNames = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"];
// [名前, 根音からの半音]。上にあるほど、同じ点数の時に優先する
const kChords = [["", [0, 4, 7]], ["m", [0, 3, 7]], ["7", [0, 4, 7, 10]], ["M7", [0, 4, 7, 11]], ["m7", [0, 3, 7, 10]],
  ["sus4", [0, 5, 7]], ["dim", [0, 3, 6]], ["m7-5", [0, 3, 6, 10]], ["aug", [0, 4, 8]], ["sus2", [0, 2, 7]],
  ["6", [0, 4, 7, 9]], ["m6", [0, 3, 7, 9]], ["add9", [0, 2, 4, 7]], ["7sus4", [0, 5, 7, 10]], ["9", [0, 2, 4, 7, 10]],
  ["M9", [0, 2, 4, 7, 11]], ["m9", [0, 2, 3, 7, 10]], ["dim7", [0, 3, 6, 9]], ["mM7", [0, 3, 7, 11]], ["5", [0, 7]]];

// 高さの並びから和音名。分からなければ ""
function chordName(pitches) {
  const classes = new Set(pitches.map((p) => p % 12));
  if (classes.size < 2) return "";
  const bass = Math.min(...pitches) % 12;
  let best = "", score = 0;
  for (const root of classes) {
    kChords.forEach(([suffix, tones], order) => {
      const missing = tones.filter((tone) => !classes.has((root + tone) % 12));
      // 省略できるのは、4音以上の和音の5度だけ
      if (missing.length && !(tones.length >= 4 && missing.length === 1 && missing[0] === 7)) return;
      const found = tones.length - missing.length, extra = classes.size - found;
      if (extra > 1) return;
      const points = found * 10 - extra * 8 - missing.length * 3 + (root === bass ? 4 : 0) - order * 0.1;
      if (points <= score) return;
      score = points;
      best = kNoteNames[root] + suffix + (bass === root ? "" : `/${kNoteNames[bass]}`);
    });
  }
  return best;
}

// 1トラックの音 [pitch, start, length, chord] のうち、和音に数えないものの番号。
// ギター音源などの奏法指示(キースイッチ)は、演奏の音から大きく離れた低い所に置かれる。
// 自動で外すと本物の低音まで落ちることがあるので、初期はオフ。手動の指定は常に効く
let autoSkip = load("autoSkip", false);
function excludedNotes(list) {
  const out = new Set();
  list.forEach(([pitch, start, , mark], i) => {
    if (mark === 1) return out.add(i);
    if (!autoSkip || mark === 2) return;
    if (pitch < 23 || pitch > 108) return out.add(i);  // 楽器の音域の外
    if (pitch >= 36) return;
    const above = list.filter((n) => n[0] > pitch && Math.floor(n[1] / 4) === Math.floor(start / 4)).map((n) => n[0]);
    if (above.length && Math.min(...above) - pitch >= 19) out.add(i);  // 同じ小節の音より1オクターブ半以上下
  });
  return out;
}

// 範囲を拍ごとに区切って和音名を付ける。同じ名前が続く所はまとめる
function estimateChords(sources, from, to) {
  const sounding = sources.flatMap((list) => {
    const out = excludedNotes(list);
    return list.filter((_, i) => !out.has(i));
  });
  const within = (begin, end) => sounding.filter(([, s, l]) => Math.min(end, s + l) - Math.max(begin, s) >= 0.2).map((n) => n[0]);
  const spans = [];
  for (let beat = from; beat < to; beat++) {
    let pitches = within(beat, beat + 1);
    // 分散和音: 1拍に3音そろわない時は、2拍まとめて見る
    if (pitches.length && new Set(pitches.map((p) => p % 12)).size < 3) {
      const half = from + Math.floor((beat - from) / 2) * 2;
      pitches = within(half, half + 2);
    }
    const name = chordName(pitches) || (new Set(pitches.map((p) => p % 12)).size >= 3 ? "？" : "");
    const last = spans[spans.length - 1];
    if (last && last.name === name) last.to = beat + 1;
    else spans.push({ name, from: beat, to: beat + 1 });
  }
  return spans.filter((span) => span.name);
}

function renderChords() {
  if (!rollOpen() || !focus) return;
  const current = notes.map(([p, s, l, c]) => [p, focus.from + s, l, c])
    .concat(rollTrack().notes.filter((n) => n[1] < focus.from));
  const sources = [current, ...peekTracks().map((track) => track.notes)];
  $("chords").replaceChildren(...estimateChords(sources, focus.from, focus.to).map((span) => {
    const node = element("span", "chord", span.name);
    node.style.left = `${((span.from - focus.from) / rollLength()) * 100}%`;
    node.style.width = `${((span.to - span.from) / rollLength()) * 100}%`;
    node.title = span.name;
    return node;
  }));
  placeChords();
}

// 和音の行は、盤の幅と横スクロールに合わせる
function placeChords() {
  $("chords").style.width = `${$("grid").offsetWidth}px`;
  $("chords").style.transform = `translateX(${-$("roll-scroll").scrollLeft}px)`;
}
function applyAutoSkip(on) {
  autoSkip = on;
  store("autoSkip", on);
  $("auto-skip").setAttribute("aria-pressed", String(on));
  if (rollOpen() && focus) renderRoll();
}
$("auto-skip").addEventListener("click", () => applyAutoSkip(!autoSkip));
$("auto-skip").setAttribute("aria-pressed", String(autoSkip));

$("roll-scroll").addEventListener("scroll", placeChords, { passive: true });
new ResizeObserver(placeChords).observe($("grid"));

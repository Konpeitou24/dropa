"use strict";

// 和音名の予想。表示中のトラックと、薄く重ねたトラックの音から判断する
// 音名はキーに合わせて書く。♭系のキーは♭、♯系は♯。C のキーは、よく使われる方を混ぜる
const kSharpNames = ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"];
const kFlatNames = ["C", "D♭", "D", "E♭", "E", "F", "G♭", "G", "A♭", "A", "B♭", "B"];
const kPlainNames = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"];
// key は主音(0 = C 〜 11 = B)
const noteNames = (key) => (key === 0 ? kPlainNames : [1, 3, 5, 8, 10].includes(key) ? kFlatNames : kSharpNames);
// [名前, 根音からの半音, 括弧で足せるテンション]。上にあるほど、同じ点数の時に優先する
const kChords = [["", [0, 4, 7]], ["m", [0, 3, 7]], ["7", [0, 4, 7, 10], [1, 2, 3, 6, 8, 9]], ["M7", [0, 4, 7, 11], [2, 6, 9]],
  ["m7", [0, 3, 7, 10], [2, 5, 9]], ["sus4", [0, 5, 7]], ["dim", [0, 3, 6]], ["m7-5", [0, 3, 6, 10], [2, 5, 8]],
  ["aug", [0, 4, 8]], ["sus2", [0, 2, 7]], ["6", [0, 4, 7, 9]], ["m6", [0, 3, 7, 9]], ["add9", [0, 2, 4, 7]],
  ["madd9", [0, 2, 3, 7]], ["7sus4", [0, 5, 7, 10], [1, 2, 9]], ["aug7", [0, 4, 8, 10], [1, 2, 3, 6]],
  ["augM7", [0, 4, 8, 11], [2, 6]], ["9", [0, 2, 4, 7, 10], [6, 8, 9]], ["M9", [0, 2, 4, 7, 11], [6, 9]],
  ["m9", [0, 2, 3, 7, 10], [5, 9]], ["69", [0, 2, 4, 7, 9], [6]], ["dim7", [0, 3, 6, 9]], ["mM7", [0, 3, 7, 11], [2]],
  ["5", [0, 7]]];
const kTensionNames = { 1: "♭9", 2: "9", 3: "♯9", 5: "11", 6: "♯11", 8: "♭13", 9: "13" };
const kSevenths = { 9: "7", M9: "M7", m9: "m7" };

// 一番もっともらしい読み。spare は、和音にもテンションにも入らない音(経過音)を許す数
function readChord(classes, bass, spare, names) {
  let best = null;
  for (const root of classes) {
    kChords.forEach(([suffix, tones, allowed = []], order) => {
      const missing = tones.filter((tone) => !classes.has((root + tone) % 12));
      // 省略できるのは、4音以上の和音の5度だけ
      if (missing.length && !(tones.length >= 4 && missing.length === 1 && missing[0] === 7)) return;
      const others = [...classes].map((c) => (c - root + 12) % 12).filter((i) => !tones.includes(i));
      let tensions = others.filter((i) => allowed.includes(i)).sort((x, y) => x - y);
      if (others.length - tensions.length > spare) return;
      const points = (tones.length - missing.length) * 10 - missing.length * 4 - tensions.length * 3
        - (others.length - tensions.length) * 8 + (root === bass ? 16 : 0) - order * 0.1;
      if (best && points <= best.points) return;
      let name = suffix;
      if (tensions.length && kSevenths[suffix]) { name = kSevenths[suffix]; tensions = [2, ...tensions]; }
      if (tensions.length) name += `(${tensions.map((i) => kTensionNames[i]).join(",")})`;
      best = { points, root, suffix, complete: !missing.length, name: names[root] + name, inversion: tones.includes((bass - root + 12) % 12) };
    });
  }
  return best;
}

// 高さの並びから和音名。分からなければ ""
function chordName(pitches, low = null, key = 0) {
  const names = noteNames(key);
  const classes = new Set(pitches.map((p) => p % 12));
  if (classes.size < 2) return "";
  const bass = (low ?? Math.min(...pitches)) % 12;
  const over = (chord) => `${chord.name}/${names[bass]}`;
  const slash = (chord) => (chord.root === bass ? chord.name : over(chord));
  // ベースを除いた上の音だけでの読み
  const rest = new Set([...classes].filter((c) => c !== bass));
  const upper = rest.size >= 3 ? readChord(rest, bass, 0, names) : null;
  // 分数aug。ベースの全音上か半音上を根音にして呼ぶ。全音上がブラックアダーコード(イキスギコード)
  if (upper?.suffix === "aug") {
    const above = (upper.root - bass + 12) % 4;  // augは長3度ずつなので、どの構成音も根音になれる
    if (above === 1 || above === 2) return `${names[(bass + above) % 12]}aug/${names[bass]}`;
  }
  // 定番の分数コード(F/G、FM7/G、Dm7/G)は、テンションより先にこう読む
  if (upper?.complete) {
    const above = (upper.root - bass + 12) % 12;
    if ((above === 10 && ["", "M7"].includes(upper.suffix)) || (above === 7 && upper.suffix === "m7")) return over(upper);
  }
  const whole = readChord(classes, bass, 0, names);
  // ベースがテンションでしかない読みより、上の和音+ベースを選ぶ
  if (whole && (whole.root === bass || whole.inversion)) return slash(whole);
  if (upper) return over(upper);
  const loose = whole || readChord(classes, bass, 1, names);
  return loose ? slash(loose) : "";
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

// 重ねたトラックの中のベース。平均が一番低く、低音域にあるもの。無ければ null
function bassLine(lists) {
  if (lists.length < 2) return null;
  const mean = (list) => list.reduce((sum, n) => sum + n[0], 0) / list.length;
  const low = lists.reduce((best, list) => (mean(list) < mean(best) ? list : best));
  return mean(low) < 52 ? low : null;  // E3より下
}

// 範囲を拍ごとに区切って和音名を付ける。同じ名前が続く所はまとめる
function estimateChords(sources, from, to, keyAt = () => 0) {
  const lists = sources.map((list) => {
    const out = excludedNotes(list);
    return list.filter((_, i) => !out.has(i));
  }).filter((list) => list.length);
  const low = bassLine(lists);
  const upper = lists.filter((list) => list !== low).flat();
  const within = (list, begin, end) => list.filter(([, s, l]) => Math.min(end, s + l) - Math.max(begin, s) >= 0.2).map((n) => n[0]);
  const classesOf = (pitches) => new Set(pitches.map((p) => p % 12));
  // その拍の上の音。分散和音で1拍に3音そろわない時は、2拍まとめて見る
  const chordAt = (beat) => {
    const one = within(upper, beat, beat + 1);
    if (!one.length || classesOf(one).size >= (low ? 2 : 3)) return one;
    const half = from + Math.floor((beat - from) / 2) * 2;
    return within(upper, half, half + 2);
  };
  const chordKey = (beat) => [...classesOf(chordAt(beat))].sort().join();
  const lowAt = (at) => {
    const heard = within(low, at, at + 1);
    if (heard.length) return Math.min(...heard);
    // 短く切るベースは、同じ小節で直前に鳴った音を引き継ぐ
    const before = low.filter(([, s]) => s < at && s >= from + Math.floor((at - from) / 4) * 4);
    return before.length ? before.reduce((last, n) => (n[1] >= last[1] ? n : last))[0] : null;
  };
  // ベースの音。歩くベースの経過音に引きずられないよう、上の和音が変わらない間は2拍の頭の音を保つ。
  // 根音と5度を行き来するだけなら、小節の頭の音を根音のままにする
  const bassAt = (beat) => {
    const half = from + Math.floor((beat - from) / 2) * 2;
    if (chordKey(beat) !== chordKey(half)) return lowAt(beat);
    const bar = from + Math.floor((beat - from) / 4) * 4;
    const first = chordKey(bar) === chordKey(half) ? lowAt(bar) : null;
    const bass = lowAt(half);
    return first !== null && bass !== null && (bass - first + 120) % 12 === 7 ? first : bass;
  };
  const spans = [];
  for (let beat = from; beat < to; beat++) {
    let pitches = chordAt(beat);
    const bass = low && pitches.length ? bassAt(beat) : null;
    if (bass !== null) pitches = [...pitches, bass];
    const name = chordName(pitches, bass, keyAt(beat)) || (classesOf(pitches).size >= 3 ? "？" : "");
    const last = spans[spans.length - 1];
    if (last && last.name === name) last.to = beat + 1;
    else spans.push({ name, from: beat, to: beat + 1 });
  }
  return spans.filter((span) => span.name);
}

// 曲の波形から読んだ和音(拍ごと)。MIDI でコードを書いていない所に、薄く出す
let audioChords = new Map();
function receiveAudioChords(beats) {
  audioChords = new Map(beats.map(([beat, bass, mask]) => [beat, [bass, mask]]));
  if (rollOpen() && focus) renderChords();
}
function withGuesses(written, from, to, keyAt) {
  const sure = written.filter((span) => span.name !== "？");
  const guesses = [];
  for (let beat = from; beat < to; beat++) {
    const heard = audioChords.get(beat);
    if (!heard || sure.some((span) => beat >= span.from && beat < span.to)) continue;
    const [bass, mask] = heard;
    const pitches = [36 + bass, ...Array.from({ length: 12 }, (_, i) => i).filter((i) => mask & (1 << i)).map((i) => 60 + i)];
    const name = chordName(pitches, 36 + bass, keyAt(beat));
    const last = guesses[guesses.length - 1];
    if (last && last.name === name && last.to === beat) last.to = beat + 1;
    else if (name) guesses.push({ name, from: beat, to: beat + 1, guess: true });
  }
  const covered = (span) => guesses.some((g) => g.from < span.to && g.to > span.from);
  return [...written.filter((span) => span.name !== "？" || !covered(span)), ...guesses].sort((a, b) => a.from - b.from);
}

function renderChords() {
  if (!rollOpen() || !focus || drumRoll) return;
  const track = rollTrack();
  // ギターは、コードの帯の音から名前を付ける(鳴る高さに直す)
  const current = track?.guitar ? harmonyNotes(track, track.notes).map(([p, s, ...rest]) => [p + shiftAt(s), s, ...rest])
    : notes.map(([p, s, l, c]) => [p, focus.from + s, l, c]).concat(rollNotes(track).filter((n) => n[1] < focus.from));
  const sources = [current, ...peekTracks().map((other) => harmonyNotes(other, rollNotes(other)))];
  const keyAt = (beat) => mod12(shiftAt(beat));
  const spans = withGuesses(estimateChords(sources, focus.from, focus.to, keyAt), focus.from, focus.to, keyAt);
  $("chords").replaceChildren(...spans.map((span) => {
    const node = element("span", span.guess ? "chord guess" : "chord", span.name);
    node.style.left = `${((span.from - focus.from) / rollLength()) * 100}%`;
    node.style.width = `${((span.to - span.from) / rollLength()) * 100}%`;
    node.title = span.name;
    return node;
  }));
  placeChords();
}

// 和音の行は、盤の幅と横スクロールに合わせる
function placeChords() {
  for (const strip of [$("chords"), $("roll-ruler")]) {
    strip.style.width = `${$("grid").offsetWidth}px`;
    strip.style.transform = `translateX(${-$("roll-scroll").scrollLeft}px)`;
  }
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

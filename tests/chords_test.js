// 和音名の予想の確認: node tests/chords_test.js
const src = require("fs").readFileSync(`${__dirname}/../ui/chords.js`, "utf8");
const chordName = new Function(`${src.split("// 1トラックの音")[0].replace(/let autoSkip.*\n/, "")}; return chordName;`)();
const n = { C: 0, Db: 1, D: 2, Eb: 3, E: 4, F: 5, Gb: 6, G: 7, Ab: 8, A: 9, Bb: 10, B: 11 };
// [期待する名前, 下から順の音]
const cases = [["C", "C E G"], ["Am", "A C E"], ["C7", "C E G Bb"], ["CM7", "C E G B"], ["Dm7", "D F A C"],
  ["Cdim", "C Eb Gb"], ["Cdim7", "C Eb Gb A"], ["Bm7-5", "B D F A"], ["Caug", "C E Ab"], ["Caug7", "C E Ab Bb"],
  ["C6", "C E G A"], ["Am7", "A C E G"], ["C69", "C E G A D"], ["Cadd9", "C E G D"], ["C9", "C E G Bb D"],
  ["C7(b9)", "C E G Bb Db"], ["C7(#9)", "C E G Bb Eb"], ["Cm7(11)", "C Eb G Bb F"], ["CM7(#11)", "C E G B Gb"],
  ["C7(13)", "C E G Bb A"], ["C7(b13)", "C E G Bb Ab"], ["C7(9,13)", "C E G Bb D A"],
  ["C/E", "E G C"], ["C/G", "G C E"], ["C7/Bb", "Bb C E G"], ["Am7/G", "G A C E"], ["F/G", "G F A C"],
  ["C/D", "D C E G"], ["FM7/G", "G F A C E"], ["Dm7/G", "G D F A C"], ["G7sus4", "G C D F"], ["G5", "G D"],
  ["Daug/C", "C Gb Bb D"], ["Abaug/F#", "Gb C E Ab"], ["C#aug/C", "C Db F A"], ["Caug/B", "B C E Ab"], ["CmM7", "C Eb G B"]];
let failed = 0;
for (const [expected, notes] of cases) {
  const got = chordName(notes.split(" ").map((name, i) => (i ? 60 : 48) + n[name]));
  if (got !== expected) { failed++; console.log(`${notes}: ${expected} -> ${got}`); }
}
console.log(failed ? `${failed} failed` : `${cases.length} chords OK`);
process.exit(failed ? 1 : 0);

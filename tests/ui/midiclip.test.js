"use strict";
// すべてのイベントを選択、MIDI ファイルとしてコピー、コピーされた MIDI ファイルの貼り付け
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

test("events can be selected, copied as MIDI and pasted from a MIDI file", async () => {
  for (const size of [{ width: 1366, height: 768 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate(() => {
      const strip = { volume: 1, pan: 0, mute: false, solo: false };
      renderState({ name: "m", bpm: 120, master: 1, inserts: [], sends: [], transpose: [[0, 2]],
        tracks: [{ id: 1, name: "a", number: 1, notes: [[60, 0, 1, 0, 100], [62, 9, 1, 0, 100]], clips: [], inserts: [], sends: {}, ...strip }] });
    });
    await page.locator("#tracks .track-head").first().click({ button: "right", position: { x: 5, y: 5 } });
    await page.getByRole("menuitem", { name: "すべてのイベントを選択" }).click();
    assert.deepEqual(await page.evaluate(() => region), { tracks: [1], from: 0, to: 12 });
    await page.evaluate(() => { window.sent.length = 0; openRegionMenu(100, 100, 1, 0); });
    await page.screenshot({ path: `/tmp/midiclip-${size.width}.png` });
    await page.getByRole("menuitem", { name: "MIDIファイルとしてコピー" }).click();
    const sent = await page.evaluate(() => window.sent.map((m) => JSON.parse(m)));
    assert.deepEqual(sent.find((m) => m.type === "copyMidi"), { type: "copyMidi", tracks: [1], from: 0, to: 12 });
    const pasted = await page.evaluate(() => {
      receiveMidiClipboard({ span: 4, rows: [[[64, 1, 1, 0, 90]]] });
      window.sent.length = 0;
      pasteRegion(1, 4);
      return JSON.parse(window.sent.at(-1)).ranges[0].notes;
    });
    assert.deepEqual(pasted, [[62, 5, 1, 0, 90]]);  // 移調の分を引いて、鳴る高さを合わせる
    assert.deepEqual(page.errors, []);
  }
});

test("Ctrl+V pastes at the playback line, wherever the mouse is", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const at = await page.evaluate(() => {
    const calls = [];
    window.pasteAtSpy = calls;
    renderTransport({ playing: false, loading: -1, metronome: false, beat: 2, count: 0 });
    const original = insertNotes;
    insertNotes = (notes) => calls.push(notes[0][1]);
    focus = { ...focus, from: 0, to: 16 };
    clipboard = [[60, 0, 1]]; clipboardSounding = false;
    commands["edit.paste"].run();
    renderTransport({ playing: false, loading: -1, metronome: false, beat: 40, count: 0 });
    commands["edit.paste"].run();  // 線が範囲の外なら、範囲の先頭
    insertNotes = original;
    return calls;
  });
  assert.deepEqual(at, [2, 0]);
  assert.deepEqual(page.errors, []);
});

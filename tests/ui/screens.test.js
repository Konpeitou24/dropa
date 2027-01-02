"use strict";
// 画面の切り替えと、最初の画面の操作
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("with the editor open, the mixer slides in over the whole page", async () => {
  const page = await app.open();
  await page.locator(".lane").first().click({ position: { x: 60, y: 10 } });
  await page.waitForTimeout(600);
  const [mixer, editor] = await page.evaluate(() => {
    openPage("mixer");
    return ["mixer", "editor"].map((id) => document.getElementById(id).getBoundingClientRect().height);
  });
  assert.ok(mixer > editor - 20, `${mixer} / ${editor}`);
  assert.deepEqual(page.errors, []);
});

test("a folder opens by double click, not by one click", async () => {
  const page = await app.open();
  await page.evaluate(() => window.deliver({ type: "folder", path: "C:\\m", parts: [{ name: "m", path: "C:\\m" }],
    projects: [], folders: [{ name: "old", path: "C:\\m\\old" }] }));
  await page.evaluate(() => { document.getElementById("editor").hidden = true; document.getElementById("start").hidden = false; window.sent.length = 0; });
  const folder = page.locator('#entries [data-path="C:\\\\m\\\\old"]');
  const asked = () => page.evaluate(() => window.sent.filter((m) => m.includes('"browse"')).length);
  await folder.click();
  assert.equal(await asked(), 0);
  await page.waitForTimeout(600);
  await folder.dblclick();
  assert.equal(await asked(), 1);
  await folder.press("Enter");
  assert.equal(await asked(), 2);
});

test("the stop-all-sound button asks the app to silence everything", async () => {
  const page = await app.open();
  await page.locator(".lane").first().waitFor();
  await page.evaluate(() => { window.sent.length = 0; });
  await page.locator("#panic").click();
  assert.deepEqual(await page.evaluate(() => window.sent.map((m) => JSON.parse(m).type)), ["panic"]);
  assert.deepEqual(page.errors, []);
});

test("a song dropped on the timeline is sent as audio, starting at that bar", async () => {
  const page = await app.open();
  await page.locator(".lane").first().waitFor();
  await page.evaluate(() => {
    window.sent.length = 0;
    const frames = 4800, wav = new DataView(new ArrayBuffer(44 + frames * 2));
    const text = (at, s) => [...s].forEach((c, i) => wav.setUint8(at + i, c.charCodeAt(0)));
    text(0, "RIFF"); wav.setUint32(4, 36 + frames * 2, true); text(8, "WAVEfmt ");
    wav.setUint32(16, 16, true); wav.setUint16(20, 1, true); wav.setUint16(22, 1, true);
    wav.setUint32(24, 48000, true); wav.setUint32(28, 96000, true); wav.setUint16(32, 2, true); wav.setUint16(34, 16, true);
    text(36, "data"); wav.setUint32(40, frames * 2, true);
    const data = new DataTransfer();
    data.items.add(new File([wav.buffer], "my song.wav", { type: "audio/wav" }));
    const area = document.querySelector(".lane .area"), box = area.getBoundingClientRect();
    const event = { dataTransfer: data, bubbles: true, cancelable: true, clientX: box.x + box.width * 0.3, clientY: box.y + 5 };
    area.dispatchEvent(new DragEvent("dragover", event));
    area.dispatchEvent(new DragEvent("drop", event));
  });
  await page.waitForFunction(() => window.sent.some((m) => m.includes('"importAudio"')));
  const sent = await page.evaluate(() => JSON.parse(window.sent.find((m) => m.includes('"importAudio"'))));
  assert.deepEqual([sent.track, sent.name, sent.total, sent.offset, sent.beat % 4], [0, "my song", 4800, 0, 0]);
  assert.ok(sent.beat > 0, String(sent.beat));
  assert.equal(await page.locator(".incoming, .drop-mark").count(), 0);
  assert.deepEqual(page.errors, []);
});

test("an audio track with a song can set the tempo from it, once per press", async () => {
  const page = await app.open();
  await page.locator(".lane").first().waitFor();
  await page.evaluate(() => {
    const strip = { volume: 1, pan: 0, mute: false, solo: false, column: -1, row: -1, notes: [], inserts: [], sends: {} };
    project.tracks.push({ id: 31, name: "song", number: 1, audio: true, clips: [[0, 8]], ...strip },
      { id: 32, name: "empty", number: 2, audio: true, clips: [], ...strip });
    renderTracks();
    window.sent.length = 0;
  });
  const shown = page.locator(".tempo-sync");
  assert.equal(await shown.count(), 1);
  await shown.click();
  await page.waitForTimeout(200);
  assert.deepEqual(await page.evaluate(() => window.sent.map((m) => JSON.parse(m)).filter((m) => m.type === "syncTempo")), [{ type: "syncTempo", id: 31 }]);
  assert.deepEqual(page.errors, []);
});

test("chords heard in a song show faintly until notes are written there", async () => {
  const page = await app.open();
  await page.locator("#tracks .track").first().dblclick({ position: { x: 20, y: 5 } });
  await page.locator(".lane").first().dblclick({ position: { x: 20, y: 5 } });
  await page.locator("#roll").waitFor();
  const read = () => page.evaluate(() => [...$("chords").children].map((c) => `${c.className}:${c.textContent}`));
  await page.evaluate(() => receiveAudioChords([[0, 0, 0x091], [1, 0, 0x091], [3, 9, 0x211]].map(([b, ...r]) => [b + focus.from, ...r])));
  assert.deepEqual((await read()).filter((c) => c.startsWith("chord guess")), ["chord guess:C", "chord guess:Am"]);
  await page.evaluate(() => { notes = [65, 69, 72].map((p) => [p, 0, 2, 0]); renderChords(); });
  const after = await read();
  assert.ok(after.includes("chord:F") && !after.includes("chord guess:C"), String(after));
  assert.deepEqual(page.errors, []);
});

test("the key of a song is asked once, then the button steps through the candidates", async () => {
  const page = await app.open();
  await page.locator(".lane").first().waitFor();
  await page.evaluate(() => {
    for (const track of project.tracks) track.notes = [];
    project.tracks.push({ id: 31, name: "song", number: 1, audio: true, clips: [[0, 8]], volume: 1, pan: 0, mute: false, solo: false, column: -1, row: -1, notes: [], inserts: [], sends: {} });
    renderTracks();
    window.sent.length = 0;
  });
  const button = page.locator(".key-detect");
  await button.click();
  const types = () => page.evaluate(() => window.sent.map((m) => JSON.parse(m)).filter((m) => m.type === "detectKey" || m.type === "setTranspose"));
  assert.deepEqual(await types(), [{ type: "detectKey", id: 31 }]);
  await page.evaluate(() => { window.sent.length = 0; receiveSongKey(31, [[7, false], [7, true]]); });
  assert.equal(await button.textContent(), "G");
  assert.deepEqual(await types(), [{ type: "setTranspose", list: [[0, -5]] }]);
  await button.click();
  assert.equal(await button.textContent(), "Em");
  assert.deepEqual(page.errors, []);
});

test("a version published while working shows the button without opening the pane", async () => {
  const page = await app.open();
  await page.locator(".lane").first().waitFor();
  await page.evaluate(() => { window.sent.length = 0; autoCheckUpdate(); });
  const checks = () => page.evaluate(() => window.sent.filter((m) => m.includes('"updateCheck"')).length);
  assert.equal(await checks(), 1);
  await page.evaluate(() => receiveUpdate({ state: "available", current: "0.1.0", next: "0.1.1", notes: "", percent: 0 }));
  assert.equal(await page.locator("#update").isVisible(), true);
  assert.equal(await page.locator("#update-pane").count(), 0);
  await page.locator("#update").click();
  await page.evaluate(() => { window.sent.length = 0; autoCheckUpdate(); });
  assert.equal(await checks(), 0);
  assert.deepEqual(page.errors, []);
});

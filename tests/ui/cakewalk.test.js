"use strict";
// 曲選びの画面の Cakewalk の曲
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

test("cakewalk projects are listed, shown and opened", async () => {
  for (const size of [{ width: 1366, height: 768 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate(() => {
      renderState(null);
      folder = { path: "C:\\songs", parts: [], folders: [], projects: [], cakewalk: [{ name: "old.cwp", path: "C:\\songs\\old.cwp" }] };
      renderFolder();
      window.sent.length = 0;
    });
    const song = page.locator("#entries .row.cakewalk");
    await song.click();
    await page.evaluate(() => renderInfo({ ok: true, path: "C:\\songs\\old.cwp", name: "old", bpm: 160, tracks: 11, size: 6000000 }));
    assert.equal(await page.locator("#info dt").count(), 3);
    await page.screenshot({ path: `/tmp/cakewalk-${size.width}.png` });
    await song.dblclick();
    const sent = await page.evaluate(() => window.sent.map((m) => JSON.parse(m)).map((m) => `${m.type} ${m.path}`));
    assert.deepEqual(sent.filter((m) => m.startsWith("open")), ["open C:\\songs\\old.cwp"]);
    assert.deepEqual(page.errors, []);
  }
});

test("folders dropped on the project screen are sent for copying", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  const result = await page.evaluate(() => {
    renderState(null);
    folder = { path: "C:\\songs", parts: [], folders: [{ name: "song", path: "C:\\songs\\song" }], projects: [] };
    renderFolder();
    const posted = [];
    window.chrome.webview.postMessageWithAdditionalObjects = (text, files) => posted.push([JSON.parse(text).type, files.length]);
    const data = new DataTransfer();
    data.items.add(new File(["x"], "song"));
    const fire = (type) => {
      const event = new DragEvent(type, { bubbles: true, cancelable: true, dataTransfer: data });
      document.querySelector("#entries").dispatchEvent(event);
      return event;
    };
    const over = fire("dragover");
    const lit = document.querySelector(".browser").classList.contains("dropping");
    fire("drop");
    const busy = !$("opening").hidden;
    showCopied(["C:\\songs\\song"]);
    return { posted, lit, busy, allowed: over.defaultPrevented, done: $("opening").hidden,
      arrived: document.querySelectorAll("#entries .row.arrived").length };
  });
  assert.deepEqual(result, { posted: [["dropFolders", 1]], lit: true, busy: true, allowed: true, done: true, arrived: 1 });
  assert.deepEqual(page.errors, []);
});

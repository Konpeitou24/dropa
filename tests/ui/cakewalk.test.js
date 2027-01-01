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

"use strict";
// 曲選びの画面の右クリックメニュー
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

test("the project list has a right-click menu for files and folders", async () => {
  for (const size of [{ width: 1366, height: 768 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate(() => {
      renderState(null);
      folder = { path: "C:\\songs", parts: [], projects: [{ name: "a.dropa", path: "C:\\songs\\a.dropa" }], folders: [{ name: "old", path: "C:\\songs\\old" }] };
      renderFolder();
      window.sent.length = 0;
    });
    const items = () => page.locator(".menu:last-of-type button");
    const pick = async (n) => { await items().nth(n).click(); await page.waitForTimeout(180); };
    const song = page.locator('#entries .row.song');
    await song.click({ button: "right" });
    assert.equal(await items().count(), 5);
    assert.ok(await items().nth(2).isDisabled());
    await page.screenshot({ path: "/tmp/startmenu.png" });
    await pick(1);
    assert.ok(await page.locator("#entries .row.song.cut").count());
    await page.locator("#entries .row", { hasText: "old" }).click({ button: "right" });
    assert.equal(await items().count(), 3);
    await pick(1);
    await song.click({ button: "right" });
    await pick(4);
    const sent = await page.evaluate(() => window.sent.map((m) => JSON.parse(m)).filter((m) => m.type.endsWith("Project")));
    assert.deepEqual(sent, [{ type: "pasteProject", path: "C:\\songs\\a.dropa", move: true }, { type: "trashProject", path: "C:\\songs\\a.dropa" }]);
    await page.locator("#entries").click({ button: "right", position: { x: 5, y: 120 } });
    await pick(0);
    assert.equal(await page.evaluate(() => document.activeElement.id), "folder-name");
    assert.deepEqual(page.errors, []);
  }
});

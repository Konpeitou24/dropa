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

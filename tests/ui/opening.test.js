"use strict";
const test = require("node:test");
const assert = require("node:assert");
const { start } = require("./harness");

test("曲を開いている間の連打は、開いた先のボタンに届かない", async () => {
  const app = await start();
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => { window.sent.length = 0; openFile("C:/a.dropa"); openFile("C:/a.dropa"); });
  const count = () => page.evaluate(() => window.sent.map(JSON.parse).filter((m) => m.type === "open" || m.type === "togglePlay").length);
  await page.locator("#play").click({ force: true });
  await page.keyboard.press("Space");
  assert.equal(await count(), 1);
  await page.evaluate(() => openDone());
  await page.waitForTimeout(600);
  assert.ok(await page.locator("#opening").isHidden());
  await page.locator("#play").click();
  assert.equal(await count(), 2);
  assert.deepEqual(page.errors, []);
  await app.stop();
});

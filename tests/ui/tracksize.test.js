"use strict";
// トラックの高さを、行の下の端を引いて変える
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("dragging the bottom edge of a track resizes only that track, double-click restores", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const tall = () => page.locator(".track").evaluateAll((list) => list.map((item) => item.offsetHeight));
  await page.waitForTimeout(500);  // 行が現れる動きが終わってから、端の位置を測る
  const flat = await tall();
  const box = await page.locator(".track").nth(0).boundingBox();
  await page.evaluate(() => { window.sent.length = 0; });
  await page.mouse.move(box.x + 100, box.y + box.height - 2);
  await page.mouse.down();
  await page.mouse.move(box.x + 100, box.y + box.height + 40, { steps: 4 });
  await page.mouse.up();
  const grown = await tall();
  assert.ok(grown[0] > flat[0] + 30 && grown[1] === flat[1], String(grown));
  assert.equal(await page.evaluate(() => window.sent.length), 0);
  await page.screenshot({ path: "/tmp/tracksize.png", clip: { x: 0, y: 0, width: 800, height: 320 } });
  const now = await page.locator(".track").nth(0).boundingBox();
  await page.mouse.dblclick(now.x + 100, now.y + now.height - 2);
  assert.deepEqual(await tall(), flat);
  assert.deepEqual(page.errors, []);
});

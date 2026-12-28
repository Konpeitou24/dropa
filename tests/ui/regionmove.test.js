"use strict";
// タイムラインで選んだ範囲を、左で引いて運ぶ
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("a right-dragged selection can be carried to another bar and track with the left button", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const area = await page.locator(".track").nth(0).locator(".area").boundingBox();
  const second = await page.locator(".track").nth(1).locator(".area").boundingBox();
  const bars = await page.evaluate(() => barsInView());
  const x = (bar) => area.x + (area.width / bars) * (bar + 0.5), y = area.y + area.height / 2;
  await page.mouse.move(x(0), y);
  await page.mouse.down({ button: "right" });
  await page.mouse.up({ button: "right" });
  await page.evaluate(() => { window.sent.length = 0; });
  await page.mouse.move(x(0), y);
  await page.mouse.down();
  await page.mouse.move(x(2), second.y + second.height / 2, { steps: 5 });
  assert.equal(await page.locator(".track").nth(1).locator(".region .ghost").count(), 4);
  await page.waitForTimeout(300);
  await page.screenshot({ path: "/tmp/region.png", clip: { x: 0, y: 0, width: 800, height: 300 } });
  await page.mouse.up();
  const message = await page.evaluate(() => window.sent.map((m) => JSON.parse(m)).find((m) => m.type === "setRanges"));
  const [source, target] = message.ranges;
  assert.deepEqual([source.track, source.from, source.to, source.notes.length], [1, 0, 4, 0]);
  assert.deepEqual([target.track, target.from, target.to], [2, 8, 12]);
  assert.equal(target.notes.filter((n) => n[1] >= 8 && n[1] < 12 && n[0] < 40).length, 4);
  assert.equal(await page.locator(".ghost").count(), 0);
  assert.deepEqual(await page.evaluate(() => region), { tracks: [2], from: 8, to: 12 });
  assert.deepEqual(page.errors, []);
});

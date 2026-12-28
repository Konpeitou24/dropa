"use strict";
// 目盛りで選んだ範囲のくり返し
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("right-dragging the ruler sets a loop and focus, right-click inside clears it, left click still seeks", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const ruler = await page.locator("#ruler").boundingBox();
  const bars = await page.evaluate(() => barsInView());
  const x = (bar) => ruler.x + (ruler.width / bars) * (bar + 0.5), y = ruler.y + ruler.height / 2;
  const sent = () => page.evaluate(() => window.sent.map((m) => { try { return JSON.parse(m); } catch { return {}; } }));
  await page.mouse.move(x(1), y);
  await page.mouse.down({ button: "right" });
  await page.mouse.move(x(2), y, { steps: 4 });
  await page.mouse.up({ button: "right" });
  assert.deepEqual((await sent()).filter((m) => m.type === "setLoop").pop(), { type: "setLoop", from: 4, to: 12 });
  assert.equal(await page.locator("#loop-range").isVisible(), true);
  assert.deepEqual(await page.evaluate(() => [focus.from, focus.to]), [4, 12]);
  await page.waitForTimeout(500);
  await page.screenshot({ path: "/tmp/loop.png", clip: { x: 0, y: 0, width: 900, height: 260 } });
  await page.mouse.click(x(1), y, { button: "right" });
  assert.deepEqual((await sent()).filter((m) => m.type === "setLoop").pop(), { type: "setLoop", from: 0, to: 0 });
  assert.equal(await page.locator("#loop-range").isVisible(), false);
  await page.mouse.click(x(3), y);
  assert.ok((await sent()).some((m) => m.type === "seek"));
  assert.deepEqual(page.errors, []);
});

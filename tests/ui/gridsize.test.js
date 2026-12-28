"use strict";
// 打ち込みの区切りと、表の線の細かさ
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("snap and grid resolution can be switched from the piano roll bar, linked or apart", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const lane = await page.locator(".track").nth(1).locator(".area").boundingBox();
  await page.mouse.click(lane.x + 10, lane.y + lane.height / 2);
  await page.locator("#snap-size").waitFor();
  const read = () => page.evaluate(() => [snapStep, gridStep, document.querySelectorAll("#grid-lines .line:not(.leaving)").length, rollLength()]);
  await page.locator("#snap-size").click();
  let [snap, grid, lines, length] = await read();
  assert.deepEqual([snap, grid, lines], [0.125, 0.125, length * 8 + 1]);
  await page.locator("#grid-link").click();
  await page.locator("#snap-size").click();
  [snap, grid] = await read();
  assert.deepEqual([snap, grid], [1, 0.125]);
  await page.locator("#grid-size").click({ button: "right" });
  assert.equal((await read())[1], 0.25);
  assert.equal(await page.locator("#snap-size b").textContent(), "1/4");
  await page.waitForTimeout(500);
  await page.screenshot({ path: "/tmp/grid1280.png" });
  await page.setViewportSize({ width: 480, height: 720 });
  await page.waitForTimeout(500);
  await page.screenshot({ path: "/tmp/grid480.png" });
  assert.equal(await page.evaluate(() => { const bar = $("roll-bar"); return bar.scrollWidth <= bar.clientWidth && $("roll-close").getBoundingClientRect().right <= innerWidth; }), true);
  assert.deepEqual(page.errors, []);
});

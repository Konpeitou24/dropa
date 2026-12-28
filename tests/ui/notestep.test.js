"use strict";
// ピアノロールのノートは、引いている間もマスの区切りで動く
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("a dragged note jumps from grid step to grid step instead of gliding", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const lane = await page.locator(".track").nth(1).locator(".area").boundingBox();
  await page.mouse.click(lane.x + 10, lane.y + lane.height / 2);
  const note = page.locator("#notes .note").first();
  await note.waitFor();
  await page.waitForTimeout(600);
  const box = await note.boundingBox();
  const step = await page.evaluate(() => ($("grid").getBoundingClientRect().width / rollLength()) * 0.25);
  await page.mouse.move(box.x + box.width / 3, box.y + box.height / 2);
  await page.mouse.down();
  const left = async (dx) => {
    await page.mouse.move(box.x + box.width / 3 + dx, box.y + box.height / 2);
    return note.evaluate((n) => parseFloat(n.style.left));
  };
  const small = await left(step * 0.3), near = await left(step * 0.9), same = await left(step * 1.3);
  await page.mouse.up();
  assert.ok(near > small);
  assert.equal(same, near);
  assert.deepEqual(page.errors, []);
});

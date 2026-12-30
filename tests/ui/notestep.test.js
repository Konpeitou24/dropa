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

test("holding Ctrl drags a note off the grid, and a Ctrl click still adds it to the selection", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const lane = await page.locator(".track").nth(1).locator(".area").boundingBox();
  await page.mouse.click(lane.x + 10, lane.y + lane.height / 2);
  const note = page.locator("#notes .note").first();
  await note.waitFor();
  await page.waitForTimeout(600);
  const step = await page.evaluate(() => ($("grid").getBoundingClientRect().width / rollLength()) * 0.25);
  const sent = () => page.evaluate(() => window.sent.filter((m) => m.includes('"setNotes"')).length);
  const picked = () => page.evaluate(() => selection.size);
  let box = await note.boundingBox();
  const at = () => [box.x + box.width / 3, box.y + box.height / 2];
  await page.evaluate(() => selection.clear());
  const earlier = await sent();  // 置いた時の分
  await page.keyboard.down("Control");
  await page.mouse.click(...at());
  assert.equal(await picked(), 1);
  await page.mouse.click(...at());
  assert.equal(await picked(), 0);
  assert.equal(await sent(), earlier);
  const before = await page.evaluate(() => notes[0][1]);
  await page.mouse.move(...at());
  await page.mouse.down();
  await page.mouse.move(at()[0] + step * 1.4, at()[1], { steps: 4 });
  await page.mouse.up();
  await page.keyboard.up("Control");
  const moved = await page.evaluate(() => notes[0][1]) - before;
  assert.ok(Math.abs(moved - 0.35) < 0.02, `moved ${moved}`);
  assert.equal(await sent(), earlier + 1);
  assert.deepEqual(page.errors, []);
});

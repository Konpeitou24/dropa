"use strict";
// トラックをまとめて選んで、運ぶ・消す
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("Ctrl+click picks several tracks; they are deleted and moved together", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => {
    const extra = (id) => ({ ...project.tracks[1], id, name: `T${id}`, notes: [] });
    project.tracks.push(extra(3), extra(4));
    renderTracks();
  });
  await page.waitForTimeout(400);
  const head = (i) => page.locator(".track").nth(i).locator(".name");
  const sent = () => page.evaluate(() => window.sent.map((m) => { try { return JSON.parse(m); } catch { return {}; } }));
  await head(0).click();
  await head(1).click({ modifiers: ["Control"] });
  assert.equal(await page.locator(".track.selected").count(), 2);
  await head(1).click({ button: "right" });
  await page.getByText("2本のトラックを削除").click();
  assert.deepEqual((await sent()).find((m) => m.type === "removeTracks"), { type: "removeTracks", ids: [1, 2] });
  const grip = await page.locator(".track").nth(0).locator(".track-grip").boundingBox();
  const row = await page.locator(".track").nth(0).boundingBox();
  await page.mouse.move(grip.x + grip.width / 2, grip.y + grip.height / 2);
  await page.mouse.down();
  await page.mouse.move(grip.x + grip.width / 2, grip.y + grip.height / 2 + row.height * 2, { steps: 8 });
  await page.mouse.up();
  assert.deepEqual((await sent()).find((m) => m.type === "moveTracks"), { type: "moveTracks", ids: [1, 2], to: 2 });
  assert.deepEqual(await page.locator(".track").evaluateAll((list) => list.map((item) => Number(item.dataset.id))), [3, 4, 1, 2]);
  assert.deepEqual(page.errors, []);
});

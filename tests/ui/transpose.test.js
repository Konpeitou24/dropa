"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

const open = async (size = { width: 1366, height: 768 }) => {
  const page = await app.open(size);
  await page.evaluate(() => { localStorage.removeItem("keyMode"); setFocus(project.tracks[1].id, 0, 16); openRoll(); });
  await page.waitForTimeout(350);
  return page;
};
const sentTranspose = (page) => page.evaluate(() => window.sent.filter((m) => m.includes("setTranspose")).map((m) => JSON.parse(m).list).pop());
const lane = async (page, bar) => {
  const box = await page.locator("#key-area").boundingBox();
  const count = await page.evaluate(() => barsInView());
  return { x: box.x + (box.width / count) * (bar + 0.5), y: box.y + box.height / 2 };
};

test("dragging up on the key lane transposes from that bar, moving notes and key colours", async () => {
  const page = await open();
  const first = () => page.evaluate(() => [notes.find((n) => n[1] === 8)[0], notes[0][0]]);
  const [laterBefore, firstBefore] = await first();
  const at = await lane(page, 2);
  await page.mouse.move(at.x, at.y);
  await page.mouse.down();
  await page.mouse.move(at.x, at.y - 25, { steps: 5 });
  await page.mouse.up();
  assert.deepEqual(await sentTranspose(page), [[8, 2]]);
  assert.deepEqual(await first(), [laterBefore + 2, firstBefore]);
  assert.equal(await page.locator(".key-span b").nth(1).innerText(), "D");
  assert.equal(await page.locator("#key-zones .key-zone").count(), 1);
  // editing writes back the written pitch
  await page.evaluate(() => { window.sent.length = 0; sendNotes(); });
  const written = await page.evaluate(() => [JSON.parse(window.sent[0]).notes, project.tracks[1].notes.filter((n) => n[1] < 16)]);
  assert.deepEqual(written[0], written[1]);
  assert.deepEqual(page.errors, []);
});

test("the key palette, the two keyboard modes, copying across keys and right-click removal", async () => {
  const page = await open();
  const at = await lane(page, 0);
  await page.mouse.click(at.x, at.y);
  await page.locator("#key-pop button").nth(2).click();
  assert.deepEqual(await sentTranspose(page), [[0, 2]]);
  const view = () => page.evaluate(() => ({ pitch: notes[0][0], tonic: $("keys").querySelector(".key.tonic").textContent, black: [...$("keys").children][127 - 61].classList.contains("black") }));
  const written = await page.evaluate(() => project.tracks[1].notes[0][0]);
  assert.deepEqual(await view(), { pitch: written + 2, tonic: "D9", black: false });
  await page.evaluate(() => setKeyMode("piano"));
  const piano = await view();
  assert.equal(piano.pitch, written);
  assert.equal(piano.black, true);
  assert.equal(await page.evaluate(() => soundShift(rollTrack(), 0)), 2);
  await page.evaluate(() => setKeyMode("follow"));
  await page.mouse.click(at.x, at.y, { button: "right" });
  assert.deepEqual(await sentTranspose(page), []);
  assert.deepEqual(page.errors, []);
});

test("the key lane and tonic settings fit every size", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1280, height: 720 }, { width: 480, height: 700 }]) {
    const page = await open(size);
    const over = await page.evaluate(() => [document.body, $("arrange"), $("key-row"), $("key-lane")]
      .map((n) => [n.scrollWidth - n.clientWidth, n.scrollHeight - n.clientHeight]).flat().filter((v) => v > 0));
    assert.deepEqual(over, []);
    const at = await lane(page, 0);
    await page.mouse.click(at.x, at.y);
    const pop = await page.locator("#key-pop").boundingBox();
    assert.ok(pop.x >= 0 && pop.x + pop.width <= size.width);
    assert.deepEqual(page.errors, []);
  }
});

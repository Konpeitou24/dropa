"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

test("picking another track keeps the focus width, and spare room shows the bars around", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1366, height: 768 }, { width: 1280, height: 720 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    const state = () => page.evaluate(() => [focus.track, focus.from, focus.to]);
    const [first, second] = await page.evaluate(() => project.tracks.map((track) => track.id));
    await page.evaluate((id) => { setFocus(id, 4, 8); openRoll(); }, second);
    await page.waitForTimeout(350);
    assert.ok(await page.locator("#aside-before .note").count() > 0);
    assert.ok(await page.locator("#aside-after .note").count() > 0);
    assert.equal(await page.evaluate(() => $("roll-scroll").scrollWidth - $("roll-scroll").clientWidth), 0);
    const [grid, ruler] = await page.evaluate(() => [$("grid").getBoundingClientRect().x, $("roll-ruler").getBoundingClientRect().x]);
    assert.ok(Math.abs(grid - ruler) < 1.5);
    await page.evaluate(() => { window.sent.length = 0; });
    const side = await page.locator("#aside-after").boundingBox();
    await page.mouse.click(side.x + side.width / 2, side.y + 40);
    assert.ok(!(await page.evaluate(() => window.sent.join())).includes("setNotes"));
    await page.locator(".track-head .name").first().click();
    assert.deepEqual(await state(), [first, 4, 8]);
    await page.evaluate(() => { setFocus(focus.track, 0, 8); openRoll(); });
    await page.locator(".lane").nth(1).click({ position: { x: 8, y: 8 } });
    assert.deepEqual(await state(), [second, 0, 8]);
    assert.deepEqual(page.errors, []);
  }
});

test("extending the focus past the visible bars keeps the grid still and flashes the scrollbar", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 0, 32); openRoll(); });
  await page.waitForTimeout(350);
  const xs = () => page.evaluate(() => [...document.querySelectorAll("#grid-lines .bar-line, #notes .note:not(.carried)")].slice(0, 6).map((n) => Math.round(n.getBoundingClientRect().x)));
  const before = await xs();
  await page.locator("#roll-longer").click();
  assert.deepEqual(await xs(), before);
  assert.ok(await page.evaluate(() => $("roll-scroll").classList.contains("flash")));
  await page.screenshot({ path: "/tmp/flash.png" });
  await page.waitForTimeout(700);
  assert.ok(!(await page.evaluate(() => $("roll-scroll").classList.contains("flash"))));
  await page.locator("#roll-shorter").click();
  assert.deepEqual(await xs(), before);
  assert.deepEqual(page.errors, []);
});

test("moving the focus sideways keeps the keyboard height and slides in from that side", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 8, 12); openRoll(); });
  await page.waitForTimeout(350);
  await page.evaluate(() => { $("roll-scroll").scrollTop = 200; });
  for (const [from, sign] of [[4, -1], [12, 1]]) {
    const x = await page.evaluate((at) => {
      setFocus(focus.track, at, at + 4);
      openRoll();
      return parseFloat($("roll-ruler").getAnimations()[0].effect.getKeyframes()[0].translate);
    }, from);
    assert.equal(Math.sign(x), sign);
    await page.waitForTimeout(450);
    assert.equal(await page.evaluate(() => $("roll-scroll").scrollTop), 200);
    assert.equal(await page.locator(".old-view").count(), 0);
    assert.equal(await page.evaluate(() => $("roll-scroll").style.overflowX), "");
  }
  assert.deepEqual(page.errors, []);
});

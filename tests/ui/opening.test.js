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

test("選んである時に何も無い所を押すと、描かずに選択だけ外れる。Esc でも外れる", async () => {
  const app = await start();
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 0, 4); openRoll(); });
  await page.waitForTimeout(350);
  const count = () => page.evaluate(() => [notes.length, selection.size]);
  const [before] = await count();
  await page.evaluate(() => selectAll());
  const box = await page.locator("#roll-scroll").boundingBox();
  await page.mouse.click(box.x + box.width - 60, box.y + 40);
  assert.deepEqual(await count(), [before, 0]);
  await page.evaluate(() => selectAll());
  await page.keyboard.press("Escape");
  assert.deepEqual(await count(), [before, 0]);
  assert.ok(await page.evaluate(() => rollOpen()));
  assert.deepEqual(page.errors, []);
  await app.stop();
});

test("どの画面の文字も、4段の大きさから選ぶ", async () => {
  const fs = require("node:fs"), path = require("node:path");
  const folder = path.join(__dirname, "../../ui/css");
  for (const name of ["driver.css", "update.css"]) {
    assert.doesNotMatch(fs.readFileSync(path.join(folder, name), "utf8"), /font-size:\s*[\d.]+rem/, name);
  }
});

test("ファイル名にできない名前では、作るボタンが押せない", async () => {
  const app = await start();
  const page = await app.open({ width: 1280, height: 720 });
  const bad = await page.evaluate(() => ["CON", "com1.x", "a/b", "a.", "あ".repeat(70)].map(badFileName));
  assert.deepEqual(bad, [true, true, true, true, true]);
  assert.deepEqual(await page.evaluate(() => ["CONcert", "曲 1", "com10"].map(badFileName)), [false, false, false]);
  await app.stop();
});

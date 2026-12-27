"use strict";
// ドラムサンプラーの画面(別ウィンドウ)
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("the drum sampler has its own window: the card and the roll button open it, pads play", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => { project.tracks[1].drum = true; renderTracks(); });
  await page.locator(".track").nth(1).locator(".sound-switch button").click();
  await page.evaluate(() => { window.sent.length = 0; });
  await page.locator("#sources .card-open").click();
  const sent = () => page.evaluate(() => window.sent.join("\n"));
  assert.match(await sent(), /panel show \{"type":"state","kind":"drum"/);
  assert.equal(await page.locator("#instrument-ui").isVisible(), true);
  await page.evaluate(() => { window.sent.length = 0; window.deliver({ type: "panel", action: "hit", id: project.tracks[1].id, pitch: 36 }); });
  await page.waitForFunction(() => window.sent.some((m) => m.includes('"audition"')));
  await page.evaluate(() => window.deliver({ type: "panel", action: "close", id: project.tracks[1].id }));
  await page.waitForFunction(() => window.sent.includes("panel hide"));
  assert.deepEqual(page.errors, []);
  for (const size of [{ width: 736, height: 307 }, { width: 1104, height: 460 }, { width: 480, height: 200 }]) {
    const panel = await app.open(size, "panel.html");
    await panel.evaluate(() => window.deliver({ type: "state", kind: "drum", id: 2, color: "#d98f6b",
      pads: [36, 38, 39, 42, 45, 46, 49, 51].map((pitch) => ({ pitch, name: `ドラム ${pitch}` })),
      text: { load: "読み込む", reset: "内蔵に戻す", builtin: "内蔵の音", close: "閉じる" } }));
    await panel.waitForFunction(() => window.sent.includes("drawn"));
    assert.equal(await panel.locator(".drum-pad").count(), 8);
    await panel.locator('.drum-pad[data-pitch="36"]').click();
    assert.match(await panel.evaluate(() => window.sent.join()), /"action":"hit","id":2,"pitch":36/);
    const over = await panel.evaluate(() => [...document.querySelectorAll("#drum-panel, .drum-grid, .drum-screen, .drum-tools")]
      .flatMap((n) => [n.scrollWidth - n.clientWidth, n.scrollHeight - n.clientHeight]).concat(document.documentElement.scrollHeight - innerHeight));
    assert.deepEqual(over.filter((v) => v > 0), []);
    await panel.screenshot({ path: `/tmp/drum${size.width}.png` });
    assert.deepEqual(panel.errors, []);
  }
});

"use strict";
// タップテンポ: 間隔から BPM を出し、打ち終わりで確定する。キーでは打てない
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

const bpms = (page) => page.evaluate(() => window.sent.filter((s) => s.includes('"setBpm"')).map((s) => JSON.parse(s)));
// 決まった時刻に叩く
const tap = (page, times) => page.evaluate((list) => {
  const real = performance.now.bind(performance);
  for (const time of list) {
    performance.now = () => time;
    document.getElementById("tap").dispatchEvent(new PointerEvent("pointerdown", { button: 0, bubbles: true, cancelable: true }));
  }
  performance.now = real;
}, times);

test("tap tempo measures the taps and commits once", async () => {
  const page = await app.open();
  await page.evaluate(() => { window.sent.length = 0; });
  await tap(page, [1000]);
  assert.deepEqual(await bpms(page), []);  // 1回では測れない
  await tap(page, [1500, 2010, 2500]);
  assert.equal(await page.locator("#bpm").inputValue(), "120");
  assert.ok((await bpms(page)).every((m) => m.commit === false));
  await page.waitForTimeout(2200);
  const last = (await bpms(page)).at(-1);
  assert.deepEqual([last.bpm, "commit" in last], [120, false]);
  assert.equal(await page.locator("#tap.counting").count(), 0);
  await page.close();
});

test("tap tempo follows a sudden change and commits before another action", async () => {
  const page = await app.open();
  await page.evaluate(() => { window.sent.length = 0; });
  await tap(page, [1000, 1500, 2000, 3000, 4000]);  // 120 から 60 へ
  assert.equal(await page.locator("#bpm").inputValue(), "60");
  await page.locator("#home").dispatchEvent("pointerdown");
  assert.equal((await bpms(page)).filter((m) => !("commit" in m)).length, 1);
  await page.close();
});

test("tap tempo has no key: Space after a tap does not tap", async () => {
  const page = await app.open();
  await page.locator("#tap").click();
  await page.evaluate(() => { window.sent.length = 0; });
  await page.keyboard.press("Space");
  await page.keyboard.press("Enter");
  assert.deepEqual(await bpms(page), []);
  assert.notEqual(await page.evaluate(() => document.activeElement.id), "tap");
  await page.close();
});

for (const [width, height] of [[1920, 1080], [1366, 768], [1280, 720], [480, 800]]) {
  test(`tap button fits ${width}x${height}`, async () => {
    const page = await app.open({ width, height });
    for (const style of ["studio", "kawaii"]) {
      await page.evaluate((s) => applyStyle(s), style);
      // kawaii の一番狭い幅では出さない
      if (style === "kawaii" && width === 480) { assert.equal(await page.locator("#tap").isVisible(), false); continue; }
      await page.locator("#tap").click();
      await page.waitForTimeout(100);
      const fit = await page.evaluate(() => {
        const box = (s) => document.querySelector(s).getBoundingClientRect();
        return { tap: box("#tap"), tools: box(".tools"), extra: document.documentElement.scrollWidth - innerWidth };
      });
      assert.ok(fit.tap.width > 0 && fit.tap.right <= fit.tools.left + 0.5 && fit.extra <= 0, `${style} ${JSON.stringify(fit)}`);
      await page.screenshot({ path: `/tmp/tap-${style}-${width}.png`, clip: { x: 0, y: 0, width, height: 80 } });
    }
    await page.close();
  });
}

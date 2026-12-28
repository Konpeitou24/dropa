const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("dragging a bar in the velocity lane changes that note and sends it once", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1366, height: 768 }, { width: 1280, height: 720 }, { width: 480, height: 720 }]) {
    const page = await app.open(size);
    await page.locator(".track .lane").nth(1).dblclick({ position: { x: 20, y: 5 } });
    const bars = page.locator("#vel-lane .vel-bars i");
    await bars.first().waitFor();
    const bar = await bars.first().boundingBox();
    const view = await page.locator("#vel-lane .vel-view").boundingBox();
    await page.evaluate(() => { window.sent.length = 0; });
    await page.mouse.move(bar.x + 1, view.y + view.height / 2);
    await page.mouse.down();
    await page.mouse.move(bar.x + 1, view.y + view.height - 4, { steps: 4 });
    await page.mouse.up();
    const sent = await page.evaluate(() => window.sent.filter((s) => String(s).includes("setNotes")).length);
    assert.equal(sent, 1);
    assert.ok(await page.evaluate(() => Math.min(...notes.map((n) => n[4])) < 30));
    const fits = await page.evaluate(() => { const r = document.getElementById("roll"), l = document.getElementById("vel-lane").getBoundingClientRect(); return l.bottom <= r.getBoundingClientRect().bottom + 1 && r.scrollHeight <= r.clientHeight + 1; });
    assert.ok(fits, `lane overflows at ${size.width}`);
    if (size.width === 1366) await page.screenshot({ path: "/tmp/i39/lane.png" });
    await page.locator("#vel-lane .vel-side").click();
    assert.ok((await page.locator("#vel-lane").boundingBox()).height < 30);
    await page.locator("#vel-lane .vel-side").click();
    assert.deepEqual(page.errors, []);
  }
});

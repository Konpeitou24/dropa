const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("the track inspector opens from the dots, follows the clicked track and closes outside", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1366, height: 768 }, { width: 1280, height: 720 }, { width: 480, height: 720 }]) {
    const page = await app.open(size);
    await page.evaluate(() => { project.tracks[1].drum = true; renderTracks(); });
    const more = page.locator(".track .more");
    await more.first().click();
    const panel = page.locator("#inspector");
    assert.ok(await panel.isVisible());
    assert.ok(await panel.locator('[data-key="inspect.swing"]').isHidden());
    await page.locator(".track").nth(1).locator(".name").click();
    assert.ok(await panel.locator('[data-key="inspect.swing"]').isVisible());
    await panel.locator('[data-key="inspect.swing"] input').fill("0.4");
    assert.match(await page.evaluate(() => window.sent.join("\n")), /"setSwing"/);
    assert.ok(await more.nth(1).evaluate((node) => node.classList.contains("changed")));
    const box = await panel.boundingBox();
    assert.ok(box.x >= 0 && box.x + box.width <= size.width && box.y >= 0 && box.y + box.height <= size.height, JSON.stringify(box));
    assert.ok(await panel.evaluate((n) => n.scrollWidth <= n.clientWidth && n.scrollHeight <= n.clientHeight));
    const inside = await page.evaluate(() => [...document.querySelectorAll(".track-head")].every((head) => head.scrollWidth <= head.clientWidth + 1 && head.scrollHeight <= head.clientHeight + 1));
    assert.ok(inside, `track head overflows at ${size.width}`);
    if (size.width === 1366) await page.screenshot({ path: "/tmp/i33/inspector.png" });
    await page.mouse.click(size.width - 3, size.height - 3);
    assert.equal(await panel.count(), 0);
    assert.deepEqual(page.errors, []);
  }
});

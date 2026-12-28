const test = require("node:test");
const assert = require("node:assert");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

const update = (page, state, extra) =>
  page.evaluate((data) => window.deliver(data), { type: "update", state, current: "0.1.3", next: "", percent: 0, ...extra });

test("a downloaded update shows a title bar button that applies it", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1366, height: 768 }, { width: 1280, height: 720 }, { width: 480, height: 720 }]) {
    const page = await app.open(size);
    assert.ok(await page.evaluate(() => window.sent.some((m) => m.includes("updateCheck"))));
    assert.ok(await page.locator("#update").isHidden());
    await update(page, "ready", { next: "0.1.4" });
    await page.locator("#update").waitFor();
    await page.evaluate(() => { openPage("look"); document.querySelector('[data-section="update"][role="tab"]').click(); });
    await page.locator("#update-apply").waitFor();
    await page.waitForTimeout(600);
    const overflow = await page.evaluate(() => [document.documentElement, document.querySelector("header"),
      document.querySelector("#settings"), document.querySelector(".settings-body")]
      .map((node) => [node.scrollWidth - node.clientWidth, node.scrollHeight - node.clientHeight]));
    assert.deepEqual(overflow, [[0, 0], [0, 0], [0, 0], [0, 0]], `${size.width}`);
    if (process.env.SHOTS) await page.screenshot({ path: `${process.env.SHOTS}/update-${size.width}.png` });
    await page.locator("#update").click();
    assert.ok(await page.evaluate(() => window.sent.some((m) => m.includes("updateApply"))));
    assert.deepEqual(page.errors, []);
  }
});

test("the chosen settings section survives switching pages", async () => {
  const page = await app.open();
  await page.evaluate(() => { openPage("look"); });
  await page.locator('#settings-tabs [data-section="cache"]').click();
  await page.evaluate(() => { openPage("edit"); openPage("look"); });
  assert.equal(await page.locator('#settings-tabs [data-section="cache"]').getAttribute("aria-selected"), "true");
  assert.equal(await page.locator('#settings [data-section="look"][role="group"]').first().getAttribute("hidden"), "");
  assert.deepEqual(page.errors, []);
});

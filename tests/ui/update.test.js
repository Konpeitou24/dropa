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
    await update(page, "ready", { next: "0.1.4", notes: "- one <b>thing</b>\r\n- two\r\n**Full Changelog**: https://example.test" });
    await page.locator("#update").waitFor();
    // ボタンから吹き出しが出る。版の名前を添えて、画面からはみ出さない
    await page.locator("#update-tip").waitFor();
    await page.waitForTimeout(400);
    assert.deepEqual(await page.locator("#update-tip > *").allTextContents(), ["更新データがあります", "0.1.4"]);
    const tip = await page.locator("#update-tip").boundingBox();
    assert.ok(tip.x >= 0 && tip.x + tip.width <= size.width, `${size.width}`);
    if (process.env.SHOTS) await page.screenshot({ path: `${process.env.SHOTS}/tip-${size.width}.png` });
    await page.locator("#update-tip").click();
    assert.equal(await page.locator("#update-pane").count(), 1);
    assert.equal(await page.locator("#update-tip").count(), 0);
    await page.locator(".pane-later").click();
    await update(page, "ready", { next: "0.1.4" });  // 同じ版では、もう出さない
    assert.equal(await page.locator("#update-tip").count(), 0);
    await update(page, "ready", { next: "0.1.4", notes: "- one <b>thing</b>\r\n- two\r\n**Full Changelog**: https://example.test" });
    await page.evaluate(() => { openPage("look"); document.querySelector('[data-section="update"][role="tab"]').click(); });
    await page.locator("#update-apply").waitFor();
    await page.waitForTimeout(600);
    const overflow = await page.evaluate(() => [document.documentElement, document.querySelector("header"),
      document.querySelector("#settings"), document.querySelector(".settings-body")]
      .map((node) => [node.scrollWidth - node.clientWidth, node.scrollHeight - node.clientHeight]));
    assert.deepEqual(overflow, [[0, 0], [0, 0], [0, 0], [0, 0]], `${size.width}`);
    if (process.env.SHOTS) await page.screenshot({ path: `${process.env.SHOTS}/update-${size.width}.png` });
    // ボタンを押すと右のペインに変更点が出る。文字はそのまま出して、後でと今すぐを選べる
    await page.locator("#update").click();
    assert.deepEqual(await page.locator("#update-pane li").allTextContents(), ["one <b>thing</b>", "two"]);
    await page.waitForTimeout(600);
    const pane = await page.locator("#update-pane").boundingBox();
    assert.ok(pane.x >= 0 && pane.x + pane.width <= size.width + 0.5 && pane.y + pane.height <= size.height + 0.5);
    if (process.env.SHOTS) await page.screenshot({ path: `${process.env.SHOTS}/pane-${size.width}.png` });
    assert.ok(!(await page.evaluate(() => window.sent.some((m) => m.includes("updateApply")))));
    await page.locator(".pane-later").click();
    assert.equal(await page.locator("#update-pane").count(), 0);
    await page.locator("#update").click();
    await page.locator(".pane-now").click();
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

test("choosing a release channel checks again with it and is remembered", async () => {
  for (const size of [{ width: 1280, height: 720 }, { width: 480, height: 720 }]) {
    const page = await app.open(size);
    await page.evaluate(() => { openPage("look"); });
    await page.locator('#settings-tabs [data-section="update"]').click();
    const pressed = () => page.locator('#update-channel [aria-pressed="true"]').getAttribute("data-channel");
    assert.equal(await pressed(), "stable");
    await page.locator('#update-channel [data-channel="dev"]').click();
    assert.equal(await pressed(), "dev");
    assert.ok(await page.evaluate(() => window.sent.some((m) => m.includes('"channel":"dev"'))));
    const overflow = await page.evaluate(() => [document.documentElement, document.querySelector(".settings-body"),
      ...document.querySelectorAll("#update-channel, #update-channel button")]
      .map((node) => Math.max(node.scrollWidth - node.clientWidth, node.scrollHeight - node.clientHeight)));
    assert.deepEqual(overflow.filter((v) => v > 0), [], `${size.width}`);
    if (process.env.SHOTS) await page.screenshot({ path: `${process.env.SHOTS}/channel-${size.width}.png` });
    await page.reload();
    assert.equal(await page.evaluate(() => load("updateChannel", "stable")), "dev");
    assert.deepEqual(page.errors, []);
  }
});

test("the Store version shows only its version number", async () => {
  const page = await app.open();
  await update(page, "store");
  await page.evaluate(() => { openPage("look"); });
  await page.locator('#settings-tabs [data-section="update"]').click();
  assert.equal(await page.locator("#update-version").textContent(), "0.1.3");
  for (const id of ["#update-channel", "#update-check", "#update-auto", "#update-apply", "#update"]) {
    assert.ok(await page.locator(id).isHidden(), id);
  }
  assert.deepEqual(page.errors, []);
});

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
    // 編集中は勝手に開かない。ボタンだけ
    assert.equal(await page.locator("#update-pane").count(), 0);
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

test("the project screen shows the news by itself, once per version", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const pane = page.locator("#update-pane");
  const home = () => page.evaluate(() => window.deliver({ type: "state", project: null }));
  const song = await page.evaluate(() => JSON.parse(JSON.stringify(project)));
  await home();
  await update(page, "ready", { next: "0.1.4", notes: "- one" });
  await pane.waitFor();
  await page.waitForTimeout(400);
  if (process.env.SHOTS) await page.screenshot({ path: `${process.env.SHOTS}/home-pane.png` });
  await page.locator(".pane-later").click();
  await update(page, "ready", { next: "0.1.4", notes: "- one" });
  await home();
  assert.equal(await pane.count(), 0);
  // 編集中に届いた版は、一覧へ戻った時に開く
  await page.evaluate((p) => window.deliver({ type: "state", project: p }), song);
  await update(page, "ready", { next: "0.1.5", notes: "- two" });
  assert.equal(await pane.count(), 0);
  await home();
  await pane.waitFor();
  assert.deepEqual(page.errors, []);
});

// 更新の通し確認は公開版で行う(手元のビルドは更新しない)
// 知らせは少し遅れて画面に届くので、届くまで待つ
const tell = async (page, state, extra) => {
  await update(page, state, extra);
  await page.waitForTimeout(50);
};
const sent = (page, type) => page.evaluate((t) => window.sent.filter((m) => m.includes(t)).length, `"${type}"`);

test("pressing update downloads, shows the time left and applies by itself", async () => {
  for (const [percent, long] of [[50, false], [10, true]]) {
    const page = await app.open({ width: 1280, height: 720 });
    await page.evaluate(() => window.deliver({ type: "state", project: null }));
    const send = (state, value = 0) => tell(page, state, { next: "0.1.4", notes: "- one", percent: value });
    await send("available");
    const now = page.locator(".pane-now"), text = page.locator(".pane-progress small"), bar = page.locator(".pane-progress i");
    await now.waitFor();
    assert.equal(await sent(page, "updateDownload"), 0);
    await now.click();
    assert.equal(await sent(page, "updateDownload"), 1);
    await send("downloading");
    assert.ok(await now.isDisabled());
    assert.equal(await text.textContent(), "残り時間を計算中…");
    await page.waitForTimeout(1100);
    await send("downloading", percent);
    assert.match(await text.textContent(), /^残り約\d+秒$/);
    assert.equal(await bar.isVisible(), long, `${percent}`);
    assert.equal(await page.locator(".pane-now.spinning").count(), long ? 0 : 1);
    if (process.env.SHOTS) await page.screenshot({ path: `${process.env.SHOTS}/${long ? "downloading" : "spinning"}.png` });
    await page.keyboard.press("Escape");
    assert.equal(await page.locator("#update-pane").count(), 1);
    assert.equal(await sent(page, "updateApply"), 0);
    await send("ready", 100);
    await send("ready", 100);
    assert.equal(await sent(page, "updateApply"), 1);
    assert.deepEqual(page.errors, []);
  }
});

test("later stops the automatic restart, and a failed download can be retried", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => window.deliver({ type: "state", project: null }));
  const send = (state) => tell(page, state, { next: "0.1.4", notes: "- one" });
  await send("available");
  await page.locator(".pane-now").click();
  await send("downloading");
  await send("failed");
  assert.equal(await page.locator(".pane-progress small").textContent(), "更新できませんでした");
  await page.locator(".pane-now").click();
  assert.equal(await sent(page, "updateDownload"), 2);
  await send("downloading");
  await page.locator(".pane-later").click();
  await send("ready");
  assert.equal(await sent(page, "updateApply"), 0);
  assert.ok(await page.locator("#update").isVisible());
  assert.deepEqual(page.errors, []);
});

test("the pane lists only what this version does not have yet", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.route("**/notes.md", (route) => route.fulfill({ body: "- two\r\n- one\r\n", contentType: "text/markdown" }));
  await page.reload();
  await page.locator(".lane").first().waitFor();
  await page.waitForFunction(() => ownNotes.size === 2);
  await page.evaluate(() => window.deliver({ type: "state", project: null }));
  await tell(page, "available", { next: "0.1.4", notes: "- three\n- two\n- one" });
  assert.deepEqual(await page.locator("#update-pane li").allTextContents(), ["three"]);
  assert.deepEqual(page.errors, []);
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

test("a notice that arrives while the page is still loading is not lost", async () => {
  const page = await app.open(undefined, "index.html", [{ type: "update", state: "ready", current: "0.1.3", next: "0.1.4", percent: 0 }]);
  await page.locator("#update").waitFor();
  assert.deepEqual(page.errors, []);
  await page.close();
});

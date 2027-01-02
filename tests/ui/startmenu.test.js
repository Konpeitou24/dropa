"use strict";
// 曲選びの画面の右クリックメニュー
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

test("the project list has a right-click menu for files and folders", async () => {
  for (const size of [{ width: 1366, height: 768 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate(() => {
      renderState(null);
      folder = { path: "C:\\songs", parts: [], projects: [{ name: "a.dropa", path: "C:\\songs\\a.dropa" }], folders: [{ name: "old", path: "C:\\songs\\old" }] };
      renderFolder();
      window.sent.length = 0;
    });
    const items = () => page.locator(".menu:last-of-type button");
    const pick = async (n) => { await items().nth(n).click(); await page.waitForTimeout(180); };
    const song = page.locator('#entries .row.song');
    await song.click({ button: "right" });
    assert.equal(await items().count(), 6);
    assert.ok(await items().nth(2).isDisabled());
    await page.screenshot({ path: "/tmp/startmenu.png" });
    await pick(1);
    assert.ok(await page.locator("#entries .row.song.cut").count());
    await page.locator("#entries .row", { hasText: "old" }).click({ button: "right" });
    assert.equal(await items().count(), 4);
    await pick(1);
    await song.click({ button: "right" });
    await pick(5);
    const sent = await page.evaluate(() => window.sent.map((m) => JSON.parse(m)).filter((m) => m.type.endsWith("Project")));
    assert.deepEqual(sent, [{ type: "pasteProject", path: "C:\\songs\\a.dropa", move: true }, { type: "trashProject", path: "C:\\songs\\a.dropa" }]);
    await page.locator("#entries").click({ button: "right", position: { x: 5, y: 120 } });
    await pick(0);
    await page.locator("#new-folder input").fill("new one");
    await page.keyboard.press("Enter");
    assert.equal(await page.locator("#new-folder").count(), 0);
    assert.deepEqual(await page.evaluate(() => JSON.parse(window.sent.at(-1))), { type: "newFolder", name: "new one" });
    assert.deepEqual(page.errors, []);
  }
});

async function songs(size) {
  const page = await app.open(size);
  await page.evaluate(() => {
    renderState(null);
    folder = { path: "C:\\songs", parts: [{ name: "C:", path: "C:\\" }, { name: "songs", path: "C:\\songs" }], projects: [{ name: "a.dropa", path: "C:\\songs\\a.dropa" }], folders: [] };
    renderFolder();
    window.sent.length = 0;
  });
  return page;
}
const sentOf = (page, type) => page.evaluate((type) => window.sent.map((m) => JSON.parse(m)).filter((m) => m.type === type), type);

test("the search box finds songs below the folder, ignoring case and character width", async () => {
  const page = await songs({ width: 1280, height: 720 });
  await page.click("#search-input");
  assert.equal((await sentOf(page, "searchProjects")).length, 1);
  await page.evaluate(() => receiveProjectIndex({ path: "C:\\songs", projects: [
    { name: "a.dropa", path: "C:\\songs\\a.dropa", folder: "" },
    { name: "Natsu Demo.dropa", path: "C:\\songs\\old\\Natsu Demo.dropa", folder: "old" }] }));
  await page.fill("#search-input", "ｎａｔｓｕ");
  assert.deepEqual(await page.locator("#entries .row small").allTextContents(), ["old"]);
  await page.fill("#search-input", "zzz");
  assert.equal(await page.locator("#entries .row").count(), 0);
  await page.press("#search-input", "Escape");
  assert.equal(await page.locator("#entries .row.song").count(), 1);
  assert.deepEqual(page.errors, []);
});

test("the address bar shows the path to copy, and a pasted path is opened", async () => {
  const page = await songs({ width: 1280, height: 720 });
  await page.locator("#crumbs").click({ position: { x: 300, y: 8 } });
  assert.equal(await page.inputValue("#address"), "C:\\songs");
  await page.fill("#address", '"D:\\music"');
  await page.press("#address", "Enter");
  assert.deepEqual(await sentOf(page, "browse"), [{ type: "browse", path: "D:\\music" }]);
  assert.equal(await page.locator("#crumbs").isVisible(), true);
  await page.click('#crumbs button >> text=songs');
  assert.equal(await page.locator("#address").isVisible(), false);
  assert.deepEqual(page.errors, []);
});

test("the project screen fits every window size with the search box", async () => {
  for (const [width, height] of [[1920, 1080], [1366, 768], [1280, 720], [480, 800]]) {
    const page = await songs({ width, height });
    await page.waitForTimeout(400);
    const over = await page.evaluate(() => [...document.querySelectorAll("html, #start, .browser, #browser-head, #search")]
      .filter((n) => n.scrollWidth > n.clientWidth || n.scrollHeight > n.clientHeight).map((n) => n.id || n.className || n.tagName));
    assert.deepEqual(over, [], `${width}x${height}`);
    await page.screenshot({ path: `/tmp/start-${width}.png` });
  }
});

test("a folder can be given a coloured icon, chosen in a small window", async () => {
  for (const [width, height] of [[1280, 720], [480, 800]]) {
    const page = await songs({ width, height });
    await page.evaluate(() => { folder.folders = [{ name: "old", path: "C:\\songs\\old" }]; renderFolder(); });
    await page.locator("#entries .row.folder").click({ button: "right" });
    await page.locator(".menu:last-of-type button").last().click();
    await page.click('#look-icons [data-value="star"]');
    await page.click('#look-colors [data-value="#ff6b6b"]');
    const picture = page.locator("#entries .row.folder svg.folder-look");
    assert.equal(await picture.evaluate((n) => n.style.color), "rgb(255, 107, 107)");
    await page.waitForTimeout(400);
    assert.deepEqual(await page.evaluate(() => [...document.querySelectorAll("html, #start, #folder-look")]
      .filter((n) => n.scrollWidth > n.clientWidth).map((n) => n.id)), []);
    await page.screenshot({ path: `/tmp/look-${width}.png` });
    await page.click('#look-icons [data-value="folder"]');
    await page.click('#look-colors [data-value=""]');
    assert.equal(await picture.count(), 0);
    await page.keyboard.press("Escape");
    assert.equal(await page.locator("#folder-look").count(), 0);
    assert.deepEqual(page.errors, []);
  }
});

test("a song can be dragged onto a folder, a place or the address to move it", async () => {
  for (const size of [{ width: 1366, height: 768 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate(() => {
      renderState(null);
      places = [{ kind: "folder", label: "elsewhere", path: "D:\\other" }];
      folder = { path: "C:\\songs", parts: [{ name: "C:", path: "C:\\" }, { name: "songs", path: "C:\\songs" }],
        projects: [{ name: "a.dropa", path: "C:\\songs\\a.dropa" }], folders: [{ name: "old", path: "C:\\songs\\old" }] };
      renderFolder();
      window.sent.length = 0;
    });
    const song = page.locator("#entries .row.song");
    const moved = () => page.evaluate(() => window.sent.map((m) => JSON.parse(m)).filter((m) => m.type === "moveProject").map((m) => m.to));
    await song.dragTo(page.locator("#entries .row.folder"));
    await song.dragTo(page.locator("#places .row"));
    await song.dragTo(page.locator("#crumbs button").first());
    await song.dragTo(page.locator("#crumbs button").last());  // 今ある場所は受け取らない
    assert.deepEqual(await moved(), ["C:\\songs\\old", "D:\\other", "C:\\"]);
    assert.equal(await page.locator(".receiving, .carried").count(), 0);
    await page.close();
  }
});

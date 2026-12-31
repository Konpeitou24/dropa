const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("the focus moves by clicking outside, widens from its edge and pans with the middle button", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  // 引いた長さと動きの関係を見るので、速さは手の動きと同じにする
  await page.evaluate(() => { $("pan-speed").value = 100; $("pan-speed").dispatchEvent(new Event("input")); $("pan-pull").value = 100; $("pan-pull").dispatchEvent(new Event("input")); });
  const lane = page.locator(".track .lane").nth(1);
  const range = () => page.evaluate(() => [focus.from, focus.to]);
  const bar = async (n) => page.evaluate((n) => { const a = document.querySelectorAll(".track .lane .area")[1].getBoundingClientRect(); return { x: a.x + (a.width / barsInView()) * (n + 0.5), y: a.y + a.height / 2, width: a.width / barsInView() }; }, n);
  const first = await bar(0);
  await page.mouse.click(first.x, first.y);
  assert.deepEqual(await range(), [0, 4]);
  await page.waitForTimeout(400);
  const box = await lane.locator(".focus").boundingBox();
  await page.mouse.move(box.x + box.width - 1, first.y);
  await page.mouse.down();
  await page.mouse.move(box.x + box.width + first.width, first.y, { steps: 4 });
  await page.mouse.up();
  assert.deepEqual(await range(), [0, 8]);
  const far = await bar(4);
  await page.mouse.click(far.x, far.y);
  assert.deepEqual(await range(), [12, 20]);
  await page.waitForTimeout(600);
  const grid = await page.locator("#grid").boundingBox();
  const view = await page.locator("#roll-scroll").boundingBox();
  const y = view.y + view.height / 2;
  await page.mouse.move(grid.x + 20, y);
  await page.mouse.down({ button: "middle" });
  // 1px 目から中身がついてきて、引き切る前に離せば戻る
  const shift = () => page.evaluate(() => parseFloat($("roll").style.getPropertyValue("--pull") || "0"));
  await page.mouse.move(grid.x + 21, y);
  assert.ok((await shift()) > 0);
  await page.mouse.move(grid.x + 80, y, { steps: 4 });
  assert.ok((await shift()) > 20);
  await page.waitForTimeout(300);
  await page.screenshot({ path: "/tmp/i39/pull.png" });
  await page.mouse.up({ button: "middle" });
  assert.deepEqual(await range(), [12, 20]);
  await page.waitForTimeout(500);
  assert.equal(await page.locator("#roll.pulling").count(), 0);
  await page.mouse.move(grid.x + 20, y);
  await page.mouse.down({ button: "middle" });
  await page.mouse.move(grid.x + 130, y, { steps: 6 });
  await page.mouse.up({ button: "middle" });
  assert.deepEqual(await range(), [8, 16]);
  assert.deepEqual(page.errors, []);
});

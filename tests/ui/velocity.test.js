const test = require("node:test");
const assert = require("node:assert");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

async function openChords(size) {
  const page = await app.open(size);
  await page.evaluate(() => { setFocus(2, 0, 16); openRoll(); });
  await page.waitForTimeout(400);
  await page.evaluate(() => {
    const s = $("roll-scroll");
    const n = document.querySelector("#notes .note");
    s.scrollTop += n.getBoundingClientRect().y - s.getBoundingClientRect().y - s.clientHeight / 2;
  });
  return page;
}
const lastSent = (page) => page.evaluate(() => {
  const sent = window.sent.filter((m) => m.includes('"setNotes"'));
  return { count: sent.length, notes: sent.length ? JSON.parse(sent.at(-1)).notes : [] };
});

test("holding V and dragging sideways draws a straight line of velocities", async () => {
  const page = await openChords();
  const grid = await page.locator("#grid").boundingBox();
  const view = await page.locator("#roll-scroll").boundingBox();
  await page.keyboard.down("v");
  await page.mouse.move(grid.x + 2, view.y + view.height - 10);
  await page.mouse.down();
  await page.mouse.move(grid.x + grid.width - 2, view.y + 10, { steps: 6 });
  await page.mouse.up();
  await page.keyboard.up("v");
  const { count, notes } = await lastSent(page);
  assert.equal(count, 1);
  const byStart = [...new Map(notes.map((n) => [n[1], n[4]]))].sort((a, b) => a[0] - b[0]).map((n) => n[1]);
  assert.equal(byStart.length, 4);
  assert.ok(byStart.every((v, i) => !i || v > byStart[i - 1]), String(byStart));
  assert.ok(!(await page.evaluate(() => $("roll").classList.contains("vel-mode"))));
  assert.deepEqual(page.errors, []);
});

test("holding V and dragging a note up or down changes only that note", async () => {
  const page = await openChords();
  const note = await page.locator("#notes .note").first().boundingBox();
  await page.keyboard.down("v");
  await page.mouse.move(note.x + 8, note.y + note.height / 2);
  await page.mouse.down();
  await page.mouse.move(note.x + 9, note.y + 60, { steps: 4 });
  await page.mouse.up();
  await page.keyboard.up("v");
  const changed = (await lastSent(page)).notes.filter((n) => n[4] !== 100);
  assert.equal(changed.length, 1);
  assert.ok(changed[0][4] < 100);
});

test("groove follows the beat and does not pile up when applied again", async () => {
  for (const size of [{ width: 1280, height: 720 }, { width: 480, height: 720 }]) {
    const page = await openChords(size);
    await page.locator("#groove-toggle").click();
    await page.evaluate(() => { $("groove-jitter").value = 0; $("groove-accent").value = 100; });
    await page.locator("#groove-again").click();
    const first = (await lastSent(page)).notes;
    assert.ok(first.every((n) => n[4] === 127), String(first.map((n) => n[4])));  // 和音はすべて小節の頭(100+30は127に丸める)
    await page.locator("#groove-again").click();
    assert.equal((await lastSent(page)).count, 1);
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth - innerWidth), 0);
    assert.deepEqual(page.errors, []);
  }
});

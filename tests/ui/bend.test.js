const test = require("node:test");
const assert = require("node:assert");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

// Chords のトラックをギターにして開く
async function openGuitar(size) {
  const page = await app.open(size);
  await page.evaluate(() => {
    project.tracks[1].guitar = true;
    setFocus(2, 0, 16);
    openRoll();
  });
  await page.waitForTimeout(400);
  await page.evaluate(() => {
    const s = $("roll-scroll");
    const n = document.querySelector("#notes .note");
    s.scrollTop += n.getBoundingClientRect().y - s.getBoundingClientRect().y - s.clientHeight / 2;
    selection = new Set([keyOf(notes[0])]);
    renderNotes();
  });
  return page;
}
const lastNote = (page) => page.evaluate(() => {
  const sent = window.sent.filter((m) => m.includes('"setNotes"'));
  return JSON.parse(sent.at(-1)).notes.find((n) => n[5] !== undefined);
});

test("bend and vibrato buttons mark the selected guitar note and draw a curve", async () => {
  const page = await openGuitar();
  await page.click('#tech-tools [data-key="2"]');
  assert.equal((await lastNote(page))[5], 2);
  assert.equal(await page.locator("#notes .note .bend").count(), 1);
  await page.click('#tech-tools [data-key="4"]');
  assert.equal((await lastNote(page))[5], 6);
  for (const key of [2, 4]) assert.equal(await page.getAttribute(`#tech-tools [data-key="${key}"]`, "aria-pressed"), "true");
  await page.click('#tech-tools [data-key="1"]');
  assert.equal((await lastNote(page))[5], 5);
  await page.click('#tech-tools [data-key="1"]');
  assert.equal((await lastNote(page))[5], 4);
  await page.click('#tech-tools [data-key="4"]');
  assert.equal(await page.locator("#notes .note .bend").count(), 0);
  assert.deepEqual(page.errors, []);
});

test("bend buttons are only for guitar tracks and fit the bar at every width", async () => {
  const plain = await app.open();
  await plain.evaluate(() => { setFocus(2, 0, 16); openRoll(); });
  assert.ok(!(await plain.locator("#tech-tools").isVisible()));
  for (const [width, height] of [[1920, 1080], [1366, 768], [1280, 720], [480, 800]]) {
    const page = await openGuitar({ width, height });
    await page.click('#tech-tools [data-key="2"]');
    await page.click('#tech-tools [data-key="4"]');
    if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/bend-${width}.png` });
    const out = await page.evaluate(() => [...document.querySelectorAll("#roll-bar button")]
      .filter((b) => b.offsetParent && b.getBoundingClientRect().right > innerWidth + 0.5).map((b) => b.id || b.dataset.key));
    assert.deepEqual(out, [], `${width}`);
  }
});

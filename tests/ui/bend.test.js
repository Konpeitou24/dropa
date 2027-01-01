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

// コードと弦の指示を持つギターの曲。押さえ方は C++ が送ってくるので、ここでは手で持たせる
async function openSong(size) {
  const page = await app.open(size);
  await page.evaluate(() => {
    const track = project.tracks[1];
    track.guitar = true;
    track.notes = [[48, 0, 4, 0, 100], [52, 0, 4, 0, 100], [55, 0, 4, 0, 100], [64, 0, 1, 0, 100], [33, 1, 0.5, 0, 100], [35, 2, 0.5, 0, 100], [32, 2, 0.25, 0, 100]];
    track.frets = [[0, 4, 0, [[-1, 3, 2, 0, 1, 0], [-1, 3, 5, 5, 5, 3], [8, 7, 5, 5, 5, 8]]]];
    setFocus(2, 0, 16);
    openRoll();
  });
  await page.waitForTimeout(400);
  return page;
}

test("the guitar roll is one screen: chords above, strings and techniques below, all scrolling together", async () => {
  for (const [width, height] of [[1920, 1080], [1366, 768], [1280, 720], [480, 800]]) {
    const page = await openSong({ width, height });
    assert.ok(await page.locator("#reach div").count() > 0);
    await page.click("#chords .chord");
    assert.equal(await page.locator("#positions button").count(), 4);
    await page.locator("#positions button").nth(2).click();
    assert.equal(await page.evaluate(() => JSON.parse(window.sent.filter((m) => m.includes('"setNotes"')).at(-1)).notes[0][5]), 2);
    assert.equal(await page.locator("#hand-keys .key").count(), 19);
    for (const top of [0, 300, 99999]) {  // どこへスクロールしても、鍵盤・名前と段がずれず、下の欄も一緒に動く
      const gaps = await page.evaluate((to) => { $("roll-scroll").scrollTop = to;
        const keys = [...$("keys").querySelectorAll(".key")], grid = $("grid").getBoundingClientRect(), row = grid.height / rowCount();
        return keys.map((k, i) => Math.abs(k.getBoundingClientRect().top - (grid.top + i * row))).concat(Math.abs($("hand-lane").getBoundingClientRect().top - (grid.top + 53 * row))); }, top);
      assert.ok(Math.max(...gaps) < 1.5, `${width} ${top}: ${Math.max(...gaps)}`);
    }
    await page.evaluate(() => { $("roll-scroll").scrollTop = guitarTop(); });
    if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/guitar-${width}.png` });
    const out = await page.evaluate(() => [...document.querySelectorAll("#roll-bar button")]
      .filter((b) => b.offsetParent && b.getBoundingClientRect().right > innerWidth + 0.5).map((b) => b.id || b.dataset.key));
    assert.deepEqual(out, [], `${width}`);
    assert.deepEqual(page.errors, []);
  }
});

test("a technique is placed on the grid line at its left, and pressing next to it does not stack another", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  await page.evaluate(() => { $("roll-scroll").scrollTop = 99999; });
  const press = async (beat) => {
    const [x, y] = await page.evaluate((b) => { const grid = $("grid").getBoundingClientRect(), lane = $("hand-lane").getBoundingClientRect();
      return [grid.x + (b / 16) * grid.width, lane.y + ((rowOf(23) - 53 + 0.5) * grid.height) / rowCount()]; }, beat);
    await page.mouse.move(x, y);
    await page.mouse.down();
    const found = await page.evaluate(() => notes.filter((n) => n[0] === 23).map((n) => n[1]));
    await page.mouse.up();
    return found;
  };
  assert.deepEqual(await press(3.2), [3]);
  assert.deepEqual(await press(3.2), [3]);
  assert.deepEqual(page.errors, []);
});

test("a switch band reaches the next switch or the end, also from an earlier range", async () => {
  const page = await openSong({ width: 480, height: 800 });
  const gap = () => page.evaluate(() => $("grid").getBoundingClientRect().right
    - document.querySelector("#hand-reach .hold").getBoundingClientRect().right);
  assert.ok(Math.abs(await gap()) < 2.5, `${await gap()}`);
  await page.evaluate(() => { setFocus(2, 16, 32); renderRoll(); });
  await page.waitForTimeout(400);
  assert.equal(await page.locator("#hand-reach .hold").count(), 1);
  assert.ok(Math.abs(await gap()) < 2.5, `${await gap()}`);
  assert.deepEqual(page.errors, []);
});

test("the lower rows cover the faded area before and after the range", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  await page.evaluate(() => { project.tracks[1].notes.push([31, 7, 0.5, 0, 100]); setFocus(2, 8, 12); renderRoll(); });
  await page.waitForTimeout(500);
  const [lane, rows] = await page.evaluate(() => [$("hand-lane"), $("rows")].map((n) => { const r = n.getBoundingClientRect(); return [r.left, r.right]; }));
  assert.ok(Math.abs(lane[0] - rows[0]) < 1.5 && Math.abs(lane[1] - rows[1]) < 1.5, `${lane} / ${rows}`);
  assert.equal(await page.locator("#hand-before .note").count(), 1);
  assert.deepEqual(page.errors, []);
});

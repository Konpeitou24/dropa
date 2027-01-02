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
    project.tracks[1].notes = [[48, 0, 4, 0, 100], [52, 0, 4, 0, 100], [55, 0, 4, 0, 100], [33, 1, 0.5, 0, 100]];
    setFocus(2, 0, 16);
    openRoll();
  });
  await page.waitForTimeout(400);
  await page.evaluate(() => {
    const s = $("roll-scroll");
    const n = document.querySelector("#notes .note:not([data-group='chord'])");
    s.scrollTop += n.getBoundingClientRect().y - s.getBoundingClientRect().y - s.clientHeight / 2;
    selection = new Set([keyOf(notes.find((x) => x[0] === 33))]);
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

// 段の縦の真ん中(下に貼り付いた段は、ずれた位置)
const addMiddle = (page) => page.evaluate(() => { window.middle = (p) => { const r = $("rows").children[rowOf(p)].getBoundingClientRect(); return r.y + r.height / 2; }; });
// コードと弦の指示を持つギターの曲。押さえ方は C++ が送ってくるので、ここでは手で持たせる
async function openSong(size, extra = []) {
  const page = await app.open(size);
  await page.evaluate((more) => {
    const track = project.tracks[1];
    track.guitar = true;
    track.notes = [[48, 0, 4, 0, 100], [52, 0, 4, 0, 100], [55, 0, 4, 0, 100], [64, 0, 1, 0, 100], [33, 1, 0.5, 0, 100], [35, 2, 0.5, 0, 100], [32, 2, 0.25, 0, 100], ...more];
    track.frets = [[0, 4, 0, [[-1, 3, 2, 0, 1, 0], [-1, 3, 5, 5, 5, 3], [8, 7, 5, 5, 5, 8]]]];
    setFocus(2, 0, 16);
    openRoll();
  }, extra);
  await page.waitForTimeout(400);
  await addMiddle(page);
  return page;
}
const sent = (page) => page.evaluate(() => JSON.parse(window.sent.filter((m) => m.includes('"setNotes"')).at(-1)).notes);
const pitchesAt = (notes, beat) => notes.filter((n) => n[1] === beat && n[0] >= 36 && n[0] < 60).map((n) => n[0]).sort((a, b) => a - b);
test("the guitar tab frames the chord fretboard and the technique rows, each scrolling on its own", async () => {
  for (const [width, height] of [[1920, 1080], [1366, 768], [1280, 720], [480, 800]]) {
    const page = await openSong({ width, height });
    assert.equal(await page.locator("#keys .key").count(), 24 + 19);
    assert.equal(await page.locator("#guitar-tabs button").count(), 2);
    const measure = () => page.evaluate(() => { const s = $("roll-scroll");
      const keys = [...$("keys").querySelectorAll(".key")], rows = [...$("rows").children];
      return { gap: Math.max(...keys.map((k, i) => Math.abs(k.getBoundingClientRect().top - rows[i].getBoundingClientRect().top))),
        over: s.scrollHeight - s.clientHeight, side: s.scrollWidth - s.clientWidth, a: split.a, b: split.b, top: split.top, bottom: split.bottom }; });
    const over = async (name, delta) => {
      const box = await page.locator(`#grid .split-frame.${name}`).boundingBox();
      await page.mouse.move(box.x + box.width / 2, box.y + box.height / 2);
      await page.mouse.wheel(0, delta);
      await page.waitForTimeout(100);
      return measure();
    };
    const first = await measure();
    assert.ok(first.gap < 1.5 && first.over <= 0 && first.side <= 0 && first.top > 40 && first.bottom > 40, `${width} ${JSON.stringify(first)}`);
    if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/guitar-${width}.png` });
    const chords = await over("a", -4000);
    assert.equal(chords.a, 0);
    assert.equal(chords.b, first.b);  // 片方を送っても、もう片方は動かない
    const hands = await over("b", 4000);
    assert.equal(hands.a, 0);
    assert.ok(hands.b >= 0 && (hands.b > 0 || hands.bottom >= 19 * 12), `${width} ${JSON.stringify(hands)}`);
    if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/scrolled-${width}.png` });
    await page.click("#chords .chord");
    assert.equal(await page.locator("#positions button").count(), 4);
    await page.locator("#positions button").nth(2).click();
    assert.equal((await sent(page)).find((n) => n[0] === 48)[5], 2);
    assert.deepEqual(page.errors, []);
    await page.close();
  }
});

test("pressing places one note on the fretboard or a technique on the pinned rows", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  const press = async (pitch, beat) => {
    const [x, y] = await page.evaluate(([p, b]) => { const grid = $("grid").getBoundingClientRect();
      const row = $("rows").children[rowOf(p)].getBoundingClientRect();
      return [grid.x + (b / 16) * grid.width, row.y + row.height / 2]; }, [pitch, beat]);
    await page.mouse.click(x, y);
    await page.waitForTimeout(50);
  };
  await press(50, 4.05);
  assert.deepEqual(pitchesAt(await sent(page), 4), [50]);
  await press(23, 5.05);
  assert.ok((await sent(page)).some((n) => n[0] === 23 && n[1] === 5));
  assert.equal(await page.locator('#notes .note[data-group="one"].pinned').count(), 1);
  assert.deepEqual(page.errors, []);
});

test("chord rows fold into one, and the melody tab is an ordinary piano roll from C4", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  await page.click("#keys .fold");
  assert.equal(await page.locator("#keys .key").count(), 1 + 19);
  assert.equal(await page.locator('#notes .note[data-group="chord"]').getAttribute("data-name"), "C");
  await page.click("#keys .fold");
  await page.click('#guitar-tabs [data-tab="melody"]');
  assert.equal(await page.locator("#keys .key").count(), 29);
  assert.equal(await page.locator("#notes .note").count(), 1);
  assert.ok(await page.locator("#reach div.far").count() > 0);
  assert.deepEqual(await page.evaluate(() => { notes[0][1] = 1; sendNotes();
    return JSON.parse(window.sent.filter((m) => m.includes('"setNotes"')).at(-1)).notes.length; }), 7);  // 隠れた音も残る
  if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/melody.png` });
  assert.deepEqual(page.errors, []);
});

test("a technique is placed on the grid line at its left, and pressing next to it does not stack another", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  const press = async (beat) => {
    const [x, y] = await page.evaluate((b) => { const grid = $("grid").getBoundingClientRect();
      return [grid.x + (b / 16) * grid.width, middle(23)]; }, beat);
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
    - document.querySelector("#reach .hold").getBoundingClientRect().right);
  assert.ok(Math.abs(await gap()) < 2.5, `${await gap()}`);
  await page.evaluate(() => { setFocus(2, 16, 32); renderRoll(); });
  await page.waitForTimeout(400);
  assert.equal(await page.locator("#reach .hold").count(), 2);  // ピック弾きと、前から続くブリッジミュート
  assert.equal(await page.locator("#reach .hold.mute").count(), 1);
  assert.ok(Math.abs(await gap()) < 2.5, `${await gap()}`);
  assert.deepEqual(page.errors, []);
});

test("vibrato and bend rows are drawn as bars whose length can be dragged", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  const at = (key, beat) => page.evaluate(([k, b]) => { const grid = $("grid").getBoundingClientRect();
    return [grid.x + (b / 16) * grid.width, middle(k)]; }, [key, beat]);
  await page.evaluate(() => { split.b = 1e4; layoutSplit(); });  // 下の段は、奏法の枠を送って出す
  await page.mouse.click(...await at(12, 2.05));  // 押すと1拍分
  assert.deepEqual((await sent(page)).find((n) => n[0] === 12).slice(1, 3), [2, 1]);
  await page.mouse.move(...await at(17, 6.05));
  await page.mouse.down();
  await page.mouse.move(...await at(17, 10), { steps: 6 });
  await page.mouse.up();
  const half = (await sent(page)).find((n) => n[0] === 17);
  assert.equal(half[1], 6);
  assert.ok(half[2] >= 3.5, `${half[2]}`);
  assert.equal(await page.locator('#notes .note[data-group="bend"].mark').count(), 0);
  if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/vibrato.png` });
  assert.deepEqual(page.errors, []);
});

test("switches never pile up on one spot, and ones that change nothing are not kept", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  const at = (key, beat) => page.evaluate(([k, b]) => { const grid = $("grid").getBoundingClientRect();
    return [grid.x + (b / 16) * grid.width, middle(k)]; }, [key, beat]);
  const press = async (key, beat) => { await page.mouse.click(...await at(key, beat)); await page.waitForTimeout(50); };
  const switches = async () => (await sent(page)).filter((n) => [34, 32, 30].includes(n[0])).map((n) => [n[0], n[1]]).sort((a, b) => a[1] - b[1]);
  await page.evaluate(() => { project.tracks[1].notes = project.tracks[1].notes.filter((n) => ![34, 32, 30].includes(n[0])); renderRoll(); });
  await press(34, 4.05);  // 何も抑えていない所の解放は残らない
  assert.deepEqual(await switches(), []);
  await press(32, 4.05);
  await press(30, 4.05);  // 同じ所は後の方だけ
  assert.deepEqual(await switches(), [[30, 4]]);
  await press(30, 8.05);  // もう効いているので、記録しない
  assert.deepEqual(await switches(), [[30, 4]]);
  await press(34, 8.05);
  assert.deepEqual(await switches(), [[30, 4], [34, 8]]);
  assert.deepEqual(page.errors, []);
});

test("the chord rows are an ordinary piano roll, and a folded chord keeps its full name", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  assert.deepEqual((await page.locator("#keys .key.tone").allTextContents()).filter(Boolean), ["C3", "C2"]);
  await page.evaluate(() => {
    const track = project.tracks[1];
    track.notes = [42, 45, 48, 52].map((p) => [p, 0, 4, 0, 100]).concat([40, 48, 55].map((p) => [p, 4, 4, 0, 100]));
    renderRoll();
  });
  await page.click("#keys .fold");
  const names = await page.locator('#notes .note[data-group="chord"]').evaluateAll((list) => list.map((n) => n.dataset.name));
  assert.deepEqual(names, ["F♯m7-5", "C/E"]);
  await page.click("#keys .fold");
  assert.deepEqual(page.errors, []);
});

test("before any switch, the pick and release rows are shown as in effect", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  const holds = () => page.locator("#reach .hold").evaluateAll((list) => list.map((n) => [n.style.left, n.style.width]));
  assert.deepEqual(await holds(), [["0%", "100%"], ["0%", "12.5%"], ["12.5%", "87.5%"]]);
  assert.deepEqual(page.errors, []);
});

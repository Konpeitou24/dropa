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
  return page;
}
const sent = (page) => page.evaluate(() => JSON.parse(window.sent.filter((m) => m.includes('"setNotes"')).at(-1)).notes);
const pitchesAt = (notes, beat) => notes.filter((n) => n[1] === beat && n[0] >= 36 && n[0] < 60).map((n) => n[0]).sort((a, b) => a - b);
// コードの段(根音)の、beat の位置
const spot = (page, root, beat) => page.evaluate(([r, b]) => { const grid = $("grid").getBoundingClientRect();
  return [grid.x + (b / 16) * grid.width, grid.y + ((rowOf(1200 + r) + 0.5) * grid.height) / rowCount()]; }, [root, beat]);

test("the guitar tab shows one row per chord with strings and techniques, all on one screen", async () => {
  for (const [width, height] of [[1920, 1080], [1366, 768], [1280, 720], [480, 800]]) {
    const page = await openSong({ width, height });
    assert.equal(await page.locator("#keys .key").count(), 7 + 19);
    assert.equal(await page.locator('#notes .note[data-group="chord"]').getAttribute("data-name"), "C");
    const [gaps, over] = await page.evaluate(() => { const keys = [...$("keys").querySelectorAll(".key")], grid = $("grid").getBoundingClientRect(), row = grid.height / rowCount();
      const s = $("roll-scroll");
      return [keys.map((k, i) => Math.abs(k.getBoundingClientRect().top - (grid.top + i * row))), s.scrollHeight - s.clientHeight]; });
    assert.ok(Math.max(...gaps) < 1.5, `${width}: ${Math.max(...gaps)}`);
    if (height >= 1080) assert.ok(over <= 0, `${width}: ${over}`);
    await page.click("#chords .chord");
    assert.equal(await page.locator("#positions button").count(), 4);
    await page.locator("#positions button").nth(2).click();
    assert.equal((await sent(page)).find((n) => n[0] === 48)[5], 2);
    if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/guitar-${width}.png` });
    await page.click('#notes .note[data-group="chord"]');
    const out = await page.evaluate(() => [...document.querySelectorAll("#roll-bar button")]
      .filter((b) => b.offsetParent && b.getBoundingClientRect().right > innerWidth + 0.5).map((b) => b.textContent));
    assert.deepEqual(out, [], `${width}`);
    assert.deepEqual(page.errors, []);
    await page.close();
  }
});

test("one press places a whole chord of the key, and its kind can be changed", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  await page.mouse.click(...await spot(page, 2, 4.1));  // Dm
  let notes = await sent(page);
  assert.deepEqual(pitchesAt(notes, 4), [38, 41, 45]);
  assert.equal(notes.find((n) => n[0] === 38)[2], 4);
  assert.deepEqual(pitchesAt(notes, 0), [48, 52, 55]);  // 打ち込んであった重ね方はそのまま
  await page.click('#chord-tools [data-kind="0"]');
  assert.deepEqual(pitchesAt(await sent(page), 4), [38, 42, 45]);
  await page.click('#chord-tools button:first-child');  // 半音下げると、段が増える
  assert.deepEqual(pitchesAt(await sent(page), 4), [37, 41, 44]);
  assert.equal(await page.locator("#keys .key.chordrow").count(), 8);
  await page.keyboard.press("Delete");
  notes = await sent(page);
  assert.deepEqual(pitchesAt(notes, 4), []);
  assert.deepEqual(pitchesAt(notes, 0), [48, 52, 55]);
  assert.equal(notes.filter((n) => n[0] >= 60 || n[0] < 36).length, 4);  // ほかの段の音は消えない
  assert.deepEqual(page.errors, []);
});

test("chord rows fold into one, and the melody tab is an ordinary piano roll from C4", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  await page.click("#keys .fold");
  assert.equal(await page.locator("#keys .key.chordrow").count(), 1);
  assert.equal(await page.locator('#notes .note[data-group="chord"]').count(), 1);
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
      return [grid.x + (b / 16) * grid.width, grid.y + ((rowOf(23) + 0.5) * grid.height) / rowCount()]; }, beat);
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
  assert.equal(await page.locator("#reach .hold").count(), 1);
  assert.ok(Math.abs(await gap()) < 2.5, `${await gap()}`);
  assert.deepEqual(page.errors, []);
});

test("vibrato and bend rows are drawn as bars whose length can be dragged", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  const at = (key, beat) => page.evaluate(([k, b]) => { const grid = $("grid").getBoundingClientRect();
    return [grid.x + (b / 16) * grid.width, grid.y + ((rowOf(k) + 0.5) * grid.height) / rowCount()]; }, [key, beat]);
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

test("the chord tab is an ordinary piano roll from C2 where notes stack freely", async () => {
  for (const [width, height] of [[1280, 720], [480, 800]]) {
    const page = await openSong({ width, height });
    await page.click('#guitar-tabs [data-tab="chord"]');
    assert.equal(await page.locator("#keys .key").count(), 24);
    assert.equal(await page.locator("#notes .note:not(.ghost)").count() >= 3, true);
    const at = (pitch, beat) => page.evaluate(([p, b]) => { const grid = $("grid").getBoundingClientRect();
      return [grid.x + (b / 16) * grid.width, grid.y + ((rowOf(p) + 0.5) * grid.height) / rowCount()]; }, [pitch, beat]);
    for (const pitch of [59, 50]) {  // C に B と D を重ねる
      await page.locator("#grid").scrollIntoViewIfNeeded();
      const spot = await at(pitch, 0.05);
      await page.mouse.click(...spot);
    }
    const notes = await sent(page);
    assert.deepEqual(pitchesAt(notes, 0), [48, 50, 52, 55, 59]);
    assert.equal(notes.find((n) => n[0] === 59)[2], await page.evaluate(() => snapStep));  // ほかの MIDI と同じ1マス
    const out = await page.evaluate(() => [...document.querySelectorAll("#roll-bar button")]
      .filter((b) => b.offsetParent && b.getBoundingClientRect().right > innerWidth + 0.5).map((b) => b.textContent));
    assert.deepEqual(out, [], `${width}`);
    if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/chord-tab-${width}.png` });
    assert.deepEqual(page.errors, []);
    await page.close();
  }
});

test("common chord kinds are on screen, and E7 and B flat can be placed", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  assert.equal(await page.locator("#chord-tools").isVisible(), true);
  const place = async (root, beat, ...buttons) => {
    await page.mouse.click(...await spot(page, root, beat));
    if (!(await page.locator('#chord-tools [data-kind="0"]').isEnabled())) await page.mouse.click(...await spot(page, root, beat));
    for (const button of buttons) await page.click(`#chord-tools ${button}`);
  };
  await place(4, 4.1, '[data-kind="2"]');
  assert.deepEqual(pitchesAt(await sent(page), 4), [40, 44, 47, 50]);
  await place(11, 8.1, "button:first-child", '[data-kind="0"]');
  assert.deepEqual(pitchesAt(await sent(page), 8), [46, 50, 53]);
  assert.equal(await page.locator("#chord-tools [data-kind]").count(), 6);
  if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/chord-kinds.png` });
  assert.deepEqual(page.errors, []);
});

test("switches never pile up on one spot, and ones that change nothing are not kept", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  const at = (key, beat) => page.evaluate(([k, b]) => { const grid = $("grid").getBoundingClientRect();
    return [grid.x + (b / 16) * grid.width, grid.y + ((rowOf(k) + 0.5) * grid.height) / rowCount()]; }, [key, beat]);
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

test("the chord tab uses named rows like the technique rows, and stacked chords keep their full name", async () => {
  const page = await openSong({ width: 1280, height: 720 });
  await page.click('#guitar-tabs [data-tab="chord"]');
  assert.equal(await page.locator("#keys .key.part.hand").count(), 24);
  assert.deepEqual((await page.locator("#keys .key").allTextContents()).slice(0, 3), ["B", "B♭", "A"]);
  if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/chord-rows.png` });
  await page.evaluate(() => {  // F♯m7-5 と C/E を積んで、ギターの段に戻る
    const track = project.tracks[1];
    track.notes = [42, 45, 48, 52].map((p) => [p, 0, 4, 0, 100]).concat([40, 48, 55].map((p) => [p, 4, 4, 0, 100]));
    renderRoll();
  });
  await page.click('#guitar-tabs [data-tab="play"]');
  const names = await page.locator('#notes .note[data-group="chord"]').evaluateAll((list) => list.map((n) => n.dataset.name));
  assert.deepEqual(names, ["F♯m7-5", "C/E"]);
  assert.deepEqual(page.errors, []);
});

test("the chord tab looks like a fretboard with tall rows that scroll", async () => {
  for (const [width, height] of [[1920, 1080], [1280, 720], [480, 800]]) {
    const page = await openSong({ width, height });
    await page.click('#guitar-tabs [data-tab="chord"]');
    await page.waitForTimeout(300);
    const m = await page.evaluate(() => { const s = $("roll-scroll"); return { over: s.scrollHeight - s.clientHeight, side: s.scrollWidth - s.clientWidth,
      row: $("rows").children[0].getBoundingClientRect().height }; });
    assert.ok(m.over > m.row * 3 && m.side <= 0, `${width} ${JSON.stringify(m)}`);
    if (process.env.SHOT) await page.screenshot({ path: `${process.env.SHOT}/fretboard-${width}.png` });
    assert.deepEqual(page.errors, []);
    await page.close();
  }
});

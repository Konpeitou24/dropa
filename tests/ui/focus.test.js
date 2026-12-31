"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

test("picking another track keeps the focus width, and spare room shows the bars around", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1366, height: 768 }, { width: 1280, height: 720 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    const state = () => page.evaluate(() => [focus.track, focus.from, focus.to]);
    const [first, second] = await page.evaluate(() => project.tracks.map((track) => track.id));
    await page.evaluate((id) => { setFocus(id, 4, 8); openRoll(); }, second);
    await page.waitForTimeout(350);
    assert.ok(await page.locator("#aside-before .note").count() > 0);
    assert.ok(await page.locator("#aside-after .note").count() > 0);
    assert.equal(await page.evaluate(() => $("roll-scroll").scrollWidth - $("roll-scroll").clientWidth), 0);
    const [grid, ruler] = await page.evaluate(() => [$("grid").getBoundingClientRect().x, $("roll-ruler").getBoundingClientRect().x]);
    assert.ok(Math.abs(grid - ruler) < 1.5);
    await page.evaluate(() => { window.sent.length = 0; });
    const side = await page.locator("#aside-after").boundingBox();
    await page.mouse.click(side.x + side.width / 2, side.y + 40);
    assert.ok(!(await page.evaluate(() => window.sent.join())).includes("setNotes"));
    await page.locator(".track-head .name").first().click();
    assert.deepEqual(await state(), [first, 4, 8]);
    await page.evaluate(() => { setFocus(focus.track, 0, 8); openRoll(); });
    await page.locator(".lane").nth(1).click({ position: { x: 8, y: 8 } });
    assert.deepEqual(await state(), [second, 0, 8]);
    assert.deepEqual(page.errors, []);
  }
});

test("extending the focus past the visible bars keeps the grid still and flashes the scrollbar", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 0, 32); openRoll(); });
  await page.waitForTimeout(350);
  const xs = () => page.evaluate(() => [...document.querySelectorAll("#grid-lines .bar-line, #notes .note:not(.carried)")].slice(0, 6).map((n) => Math.round(n.getBoundingClientRect().x)));
  const before = await xs();
  await page.locator("#roll-longer").click();
  assert.deepEqual(await xs(), before);
  assert.ok(await page.evaluate(() => $("roll-scroll").classList.contains("flash")));
  await page.screenshot({ path: "/tmp/flash.png" });
  await page.waitForTimeout(700);
  assert.ok(!(await page.evaluate(() => $("roll-scroll").classList.contains("flash"))));
  await page.locator("#roll-shorter").click();
  assert.deepEqual(await xs(), before);
  assert.deepEqual(page.errors, []);
});

test("moving the focus sideways keeps the keyboard height and slides in from that side", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 8, 12); openRoll(); });
  await page.waitForTimeout(350);
  await page.evaluate(() => { $("roll-scroll").scrollTop = 200; });
  for (const [from, sign] of [[4, -1], [12, 1]]) {
    const x = await page.evaluate((at) => {
      setFocus(focus.track, at, at + 4);
      openRoll();
      return parseFloat($("roll-ruler").getAnimations()[0].effect.getKeyframes()[0].translate);
    }, from);
    assert.equal(Math.sign(x), sign);
    await page.waitForTimeout(450);
    assert.equal(await page.evaluate(() => $("roll-scroll").scrollTop), 200);
    assert.equal(await page.locator(".old-view").count(), 0);
    assert.equal(await page.evaluate(() => $("roll-scroll").style.overflowX), "");
  }
  assert.deepEqual(page.errors, []);
});

test("playback that leaves the focus scrolls the song under a ghosted view, and stopping returns", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1280, height: 720 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate(() => { setFocus(project.tracks[1].id, 4, 8); openRoll(); });
    await page.waitForTimeout(350);
    const play = (playing, beat) => page.evaluate((data) => renderTransport(data), { type: "transport", playing, metronome: false, beat });
    await play(true, 5);
    assert.equal(await page.locator("#follow-notes").count(), 0);
    await play(true, 20);
    // 曲は描画の回数だけ少しずつ流れるので、バーが入るまで待つ
    await page.waitForFunction(() => {
      const head = document.querySelector("#follow-notes .follow-head")?.getBoundingClientRect().x;
      const box = $("follow-notes")?.getBoundingClientRect();
      return box && head >= box.x && head < box.x + box.width;
    }, null, { timeout: 8000 }).catch(() => {});  // 入らなければ、下の確認で値を出して落ちる
    assert.ok(await page.locator("#follow-notes .follow-head").isVisible());
    assert.ok(await page.locator("#follow-notes .follow-dim").count() > 0);
    const [head, box] = await page.evaluate(() => [$("follow-notes").querySelector(".follow-head").getBoundingClientRect().x,
      $("follow-notes").getBoundingClientRect().toJSON()]);
    assert.ok(head >= box.x && head < box.x + box.width, `${head} in ${box.x}+${box.width}`);
    assert.equal(await page.evaluate(() => $("roll-scroll").scrollWidth - $("roll-scroll").clientWidth), 0);
    if (size.width === 1280) await page.screenshot({ path: "/tmp/follow.png" });
    await play(false, 20);
    // 戻る動きは描画の回数に左右されるので、消えるまで待つ
    await page.locator("#follow-ruler").waitFor({ state: "detached", timeout: 5000 });
    assert.equal(await page.locator("#follow-notes, #follow-ruler").count(), 0);
    assert.ok(!(await page.evaluate(() => $("roll").classList.contains("following"))));
    assert.deepEqual(page.errors, []);
  }
});

test("the track handle shows up on hover in both styles", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.locator(".track").first().hover();
  await page.waitForTimeout(150);
  await page.screenshot({ path: "/tmp/grip.png", clip: { x: 0, y: 40, width: 420, height: 220 } });
  assert.deepEqual(page.errors, []);
});

test("the first unnamed track has no number, and numbering starts from the second", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const names = await page.evaluate(() => [1, 2, 3].map((number) => defaultName({ id: 9, number })).concat(defaultName({ id: 9, number: 1, drum: true })));
  assert.deepEqual(names, ["トラック", "トラック 1", "トラック 2", "ドラム"]);
});

test("Shift+wheel past the end of the focus moves the focus by a bar, keeping its width", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate(() => { setFocus(project.tracks[1].id, 4, 12); openRoll(); });
    await page.waitForTimeout(350);
    const state = () => page.evaluate(() => [focus.from, focus.to]);
    const wheel = (delta) => page.evaluate((d) => scrollRoll(d), delta);
    await page.evaluate(() => { const s = $("roll-scroll"); s.scrollLeft = s.scrollWidth; });
    await wheel(100);
    assert.deepEqual(await state(), [8, 16]);
    await page.evaluate(() => { $("roll-scroll").scrollLeft = 0; });
    await wheel(-100);
    assert.deepEqual(await state(), [4, 12]);
    await wheel(-100);
    assert.deepEqual(await state(), [0, 8]);
    await wheel(-100);
    assert.deepEqual(await state(), [0, 8]);
    assert.deepEqual(page.errors, []);
  }
});

test("notes stay on their rows while the roll is zooming", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 4, 8); openRoll(); });
  await page.waitForTimeout(400);
  for (const keys of [["Control"], ["Control", "Shift"]]) {
    const worst = await page.evaluate((list) => {
      const box = $("grid").getBoundingClientRect();
      zoomRoll({ deltaY: -100, clientX: box.x + 100, clientY: 500 }, list.length > 1);
      return Math.max(...noteNodes().map((n) => Math.abs(n.getBoundingClientRect().y - $("rows").children[rowOf(n.value[0])].getBoundingClientRect().y - 1)));
    }, keys);
    assert.ok(worst < 1.5, String(worst));
  }
});

test("Shift+wheel scrolls the arrange view sideways without an end, but not before bar 1", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  const box = await page.locator(".lane").first().boundingBox();
  await page.mouse.move(box.x + 200, box.y + 10);
  const first = () => page.evaluate(() => Number($("ruler").dataset.first));
  await page.keyboard.down("Shift");
  for (let i = 0; i < 60; i++) await page.mouse.wheel(0, 400);
  await page.waitForTimeout(300);
  const far = await first();
  assert.ok(far > 100, String(far));
  for (let i = 0; i < 80; i++) await page.mouse.wheel(0, -400);
  await page.waitForTimeout(300);
  assert.equal(await first(), 0);
  await page.keyboard.up("Shift");
  assert.deepEqual(page.errors, []);
});

test("the roll zooms out past the focus width, showing the bars around as ghosts", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 8, 12); openRoll(); });
  await page.waitForTimeout(400);
  const [grid, view, ghosts, overflow] = await page.evaluate(() => {
    for (let i = 0; i < 12; i++) { const box = $("grid").getBoundingClientRect(); zoomRoll({ deltaY: 100, clientX: box.x + 5, clientY: 600 }, true); }
    return [$("grid").offsetWidth, $("roll-scroll").clientWidth, document.querySelectorAll(".aside-area .note").length,
      $("roll-scroll").scrollWidth - $("roll-scroll").clientWidth];
  });
  assert.ok(grid < view / 4, `${grid} of ${view}`);
  assert.ok(ghosts > 0);
  assert.equal(overflow, 0);
  assert.deepEqual(page.errors, []);
});

test("middle-dragging keeps the sides visible, and moving by hand while following stops following", async () => {
  const page = await app.open({ width: 1400, height: 720 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 8, 12); openRoll(); });
  await page.waitForTimeout(350);
  const box = await page.locator("#roll-scroll").boundingBox();
  const drag = async (dx, dy, during) => {
    await page.mouse.move(box.x + box.width / 2, box.y + 100);
    await page.mouse.down({ button: "middle" });
    await page.mouse.move(box.x + box.width / 2 + dx, box.y + 100 + dy, { steps: 4 });
    await during?.();
    await page.mouse.up({ button: "middle" });
  };
  await drag(-60, 0, async () => {
    // 引いている間も、横の薄い所は切り落とされない
    assert.match(await page.evaluate(() => getComputedStyle($("grid")).clipPath), /inset\(0px -\d/);
  });
  const follow = () => page.locator("#follow").getAttribute("aria-pressed");
  const play = (beat) => page.evaluate((at) => renderTransport({ type: "transport", playing: true, metronome: false, beat: at }), beat);
  await play(20);
  await page.locator("#follow-notes").waitFor();
  await drag(0, 40);
  assert.equal(await follow(), "true");
  await drag(-40, 0);
  assert.equal(await follow(), "false");
  assert.equal(await page.locator("#follow-notes").count(), 0);
  await play(28);
  assert.equal(await page.locator("#follow-notes").count(), 0);
  assert.ok(await page.evaluate(() => focus.from > 8));
  assert.deepEqual(page.errors, []);
});

test("a right-drag selection can start outside the focus and only picks notes inside it", async () => {
  const page = await app.open({ width: 1400, height: 720 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 8, 12); openRoll(); });
  await page.waitForTimeout(350);
  const [side, grid] = await page.evaluate(() => [$("aside-before").getBoundingClientRect().toJSON(), $("grid").getBoundingClientRect().toJSON()]);
  const view = await page.locator("#roll-scroll").boundingBox();
  await page.mouse.move(side.x + 20, view.y + 10);
  await page.mouse.down({ button: "right" });
  await page.mouse.move(grid.right - 10, view.y + view.height - 10, { steps: 5 });
  await page.mouse.up({ button: "right" });
  assert.ok(await page.evaluate(() => selection.size > 0 && [...selection].every((key) => notes.some((note) => keyOf(note) === key))));
  assert.equal(await page.evaluate(() => focus.from), 8);
  assert.deepEqual(page.errors, []);
});

test("middle-drag moves the piano roll at the chosen speed", async () => {
  const page = await app.open({ width: 1400, height: 720 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 8, 12); openRoll(); });
  await page.waitForTimeout(350);
  const box = await page.locator("#roll-scroll").boundingBox();
  const drag = async () => {
    await page.evaluate(() => { $("roll-scroll").scrollTop = 200; });
    await page.mouse.move(box.x + box.width / 2, box.y + 150);
    await page.mouse.down({ button: "middle" });
    await page.mouse.move(box.x + box.width / 2, box.y + 50, { steps: 4 });
    await page.mouse.up({ button: "middle" });
    return page.evaluate(() => $("roll-scroll").scrollTop - 200);
  };
  assert.equal(await drag(), 50);
  await page.evaluate(() => { const range = $("pan-speed"); range.value = 100; range.dispatchEvent(new Event("input")); });
  assert.equal(await drag(), 100);
  assert.deepEqual(page.errors, []);
});

test("how far to pull before moving to the next bars can be chosen", async () => {
  const page = await app.open({ width: 1400, height: 720 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 8, 12); openRoll(); });
  await page.waitForTimeout(350);
  const box = await page.locator("#roll-scroll").boundingBox();
  const drag = async () => {
    await page.mouse.move(box.x + box.width / 2, box.y + 100);
    await page.mouse.down({ button: "middle" });
    await page.mouse.move(box.x + box.width / 2 - 120, box.y + 100, { steps: 6 });
    await page.mouse.up({ button: "middle" });
    await page.waitForTimeout(400);
    return page.evaluate(() => focus.from);
  };
  assert.equal(await drag(), 8);
  await page.evaluate(() => { $("pan-pull").value = 100; $("pan-pull").dispatchEvent(new Event("input")); });
  assert.equal(await drag(), 12);
  assert.deepEqual(page.errors, []);
});

test("the overlay choice is kept in the song", async () => {
  const page = await app.open({ width: 1400, height: 720 });
  await page.evaluate(() => { window.sent.length = 0; togglePeek(project.tracks[1].id); });
  const id = await page.evaluate(() => project.tracks[1].id);
  assert.ok((await page.evaluate(() => window.sent)).includes(JSON.stringify({ type: "setPeek", ids: [id] })));
  assert.deepEqual(await page.evaluate(() => [...peeked()]), [id]);
  await page.evaluate(() => { project.peek = []; });
  assert.deepEqual(await page.evaluate(() => [...peeked()]), []);
  assert.deepEqual(page.errors, []);
});

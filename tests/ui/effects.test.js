const { test, before, after } = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness.js");

let app;
before(async () => { app = await start(); });
after(async () => { await app.stop(); });

async function openFx(size) {
  const page = await app.open(size);
  await page.evaluate(() => {
    project.inserts = [];
    project.tracks[0].inserts = [{ id: 1, type: "eq", on: true, values: [0.5, 0.5, 0.5, 0.5] },
      { id: 2, type: "delay", on: true, values: [0.6, 0.35, 0.25, 1] }];
    for (const track of project.tracks.slice(1)) track.inserts = [];
    openPage("mixer");
    window.renderMixer();
    openEffects(project.tracks[0].id);
  });
  await page.locator("#effects").waitFor();
  return page;
}
const sent = async (page, type) => (await page.evaluate(() => window.sent))
  .filter((m) => m.startsWith(`{"type":"${type}",`)).map((m) => JSON.parse(m));

test("effects are listed in a pane and added, switched and removed", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  assert.equal(await page.locator("#effect-list .effect").count(), 2);
  assert.equal(await page.locator("#cells .toggle.fx").first().getAttribute("data-count"), "2");
  await page.click('#effect-add [data-type="reverb"]');
  assert.equal((await sent(page, "addEffect"))[0].effect, "reverb");
  await page.click("#effect-list .effect-eq .power");
  const off = (await sent(page, "setEffect")).at(-1);
  assert.deepEqual([off.id, off.on, off.commit], [1, false, true]);
  await page.click("#effect-list .effect-delay .remove");
  assert.equal((await sent(page, "removeEffect"))[0].id, 2);
  const head = await page.locator("#effect-list .effect-delay > header > span").boundingBox();
  await page.mouse.move(head.x + 3, head.y + 3);
  await page.mouse.down();
  await page.mouse.move(head.x + 3, head.y - 260, { steps: 5 });
  await page.mouse.up();
  assert.deepEqual((await sent(page, "moveEffect")).map((m) => [m.id, m.to]), [[2, 0]]);
  await page.click("#effects header .close");
  assert.equal(await page.locator("#effects").isVisible(), false);
  assert.deepEqual(page.errors, []);
});

test("sends are fed from a track and opened as their own chain", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  await page.click("#effect-sends .send-add");
  assert.equal((await sent(page, "addSend"))[0].effect, "reverb");
  await page.evaluate(() => {
    project.sends = [{ id: 5, level: 1, inserts: [{ id: 9, type: "reverb", on: true, values: [0.5, 0.5, 1, 1] }] }];
    project.tracks[0].sends = { 5: 0.3 };
    window.renderMixer();
  });
  assert.equal(await page.textContent("#effect-sends output"), "30%");
  const rail = await page.locator("#effect-sends .param").boundingBox();
  await page.mouse.click(rail.x + 5, rail.y + rail.height / 2);
  await page.mouse.move(rail.x + rail.width * 0.3, rail.y + rail.height / 2);
  await page.mouse.down();
  await page.mouse.move(rail.x + rail.width, rail.y + rail.height / 2, { steps: 4 });
  await page.mouse.up();
  const moved = (await sent(page, "setSend")).at(-1);
  assert.deepEqual([moved.id, moved.commit, moved.amount > 0.5], [5, true, true]);
  await page.click("#effect-sends .send-name");
  assert.equal(await page.textContent("#effects-name"), "センド A");
  assert.equal(await page.locator("#effect-list .effect-reverb").count(), 1);
  await page.click("#effect-sends .send-remove");
  assert.equal((await sent(page, "removeSend"))[0].id, 5);
  assert.deepEqual(page.errors, []);
});

test("the effect pane fits every window size without sideways scrolling", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1280, height: 720 }, { width: 480, height: 800 }]) {
    const page = await openFx(size);
    const over = await page.evaluate(() => ["effects", "effect-list", "effect-add"].map((id) => $(id).scrollWidth - $(id).clientWidth)
      .concat(document.documentElement.scrollWidth - innerWidth));
    assert.deepEqual(over, [0, 0, 0, 0], JSON.stringify(size));
  }
});

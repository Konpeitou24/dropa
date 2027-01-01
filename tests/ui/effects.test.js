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
    for (const track of project.tracks) track.inserts = [];
    project.tracks[0].inserts = [{ id: 1, type: "gain", on: true, values: [0.5, 0, 0, 0] },
      { id: 2, type: "gain", on: true, values: [0.625, 0, 0, 0] }];
    openPage("mixer");
    window.renderMixer();
    openEffects(project.tracks[0].id);
  });
  await page.locator("#effects").waitFor();
  return page;
}
const sent = async (page, type) => (await page.evaluate(() => window.sent))
  .filter((m) => m.startsWith(`{"type":"${type}",`)).map((m) => JSON.parse(m));

test("the pane lists names only and effects are added, switched, reordered and removed", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  assert.equal(await page.locator("#effect-list .effect").count(), 2);
  assert.equal(await page.locator(".fx-window").count(), 0);
  assert.equal(await page.textContent("#effect-list .effect:nth-child(2) output"), "+6.0 dB");
  await page.click('#effect-add [data-type="gain"]');
  assert.equal((await sent(page, "addEffect"))[0].effect, "gain");
  await page.click("#effect-list .effect:first-child .power");
  const off = (await sent(page, "setEffect")).at(-1);
  assert.deepEqual([off.id, off.on, off.commit], [1, false, true]);
  const second = await page.locator("#effect-list .effect:nth-child(2) .effect-open").boundingBox();
  await page.mouse.move(second.x + 10, second.y + 5);
  await page.mouse.down();
  await page.mouse.move(second.x + 10, second.y - 80, { steps: 5 });
  await page.mouse.up();
  assert.deepEqual((await sent(page, "moveEffect")).map((m) => [m.id, m.to]), [[2, 0]]);
  assert.equal(await page.locator(".fx-window").count(), 0, "a drag does not open the screen");
  await page.click("#effect-list .effect:first-child .remove");
  assert.equal((await sent(page, "removeEffect")).length, 1);
  assert.deepEqual(page.errors, []);
});

test("screens open in windows side by side, can be moved, and set the gain", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  for (const open of await page.locator("#effect-list .effect-open").all()) await open.click();
  const [a, b] = await page.locator(".fx-window").evaluateAll((nodes) => nodes.map((n) => n.getBoundingClientRect().toJSON()));
  assert.ok(b.left >= a.right, "windows do not cover each other");
  const window1 = page.locator(".fx-window").first();
  const input = window1.locator("input");
  await input.fill("-12");
  await input.press("Enter");
  let message = (await sent(page, "setEffect")).at(-1);
  assert.deepEqual([message.id, message.values[0], message.commit], [1, 0.25, true]);
  await input.fill("99");
  await input.press("Enter");
  assert.equal((await sent(page, "setEffect")).at(-1).values[0], 1);
  const knob = await window1.locator(".gain-cap").boundingBox();
  await page.mouse.dblclick(knob.x + knob.width / 2, knob.y + knob.height / 2);
  assert.equal((await sent(page, "setEffect")).at(-1).values[0], 0.5);
  await page.mouse.move(knob.x + knob.width / 2, knob.y + knob.height / 2);
  await page.mouse.down();
  await page.mouse.move(knob.x + knob.width / 2, knob.y - 20, { steps: 4 });
  await page.mouse.up();
  message = (await sent(page, "setEffect")).at(-1);
  assert.ok(message.values[0] > 0.5 && message.commit);
  const head = await window1.locator("header").boundingBox();
  await page.mouse.move(head.x + 60, head.y + 5);
  await page.mouse.down();
  await page.mouse.move(2000, 2000, { steps: 4 });
  await page.mouse.up();
  const [moved, area] = await Promise.all([window1.boundingBox(), page.locator("#mixer").boundingBox()]);
  assert.ok(moved.x + moved.width <= area.x + area.width + 0.5 && moved.y + moved.height <= area.y + area.height + 0.5, "stays inside");
  await window1.locator(".close").click();
  assert.equal(await page.locator(".fx-window").count(), 1);
  await page.evaluate(() => { project.tracks[0].inserts = []; window.renderMixer(); });
  assert.equal(await page.locator(".fx-window").count(), 0, "removed effects close their windows");
  assert.deepEqual(page.errors, []);
});

test("VST3 effects are picked in the pane and open their own screen", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  assert.equal(await page.locator("#effect-plugins").isVisible(), false);
  await page.click("#effect-vst3");
  assert.equal((await sent(page, "scanPlugins")).length, 1);
  await page.locator("#effect-plugins button").first().waitFor();
  assert.deepEqual(await page.locator("#effect-plugins button > span").allTextContents(), ["Air", "Bright"]);
  await page.click("#effect-plugins button:first-child");
  const added = (await sent(page, "addEffect"))[0];
  assert.deepEqual([added.effect, added.path, added.classId, added.name], ["vst3", "C:/a.vst3", "A", "Air"]);
  assert.equal(await page.locator("#effect-plugins").isVisible(), false);
  await page.evaluate(() => {
    project.tracks[0].inserts = [{ id: 7, type: "vst3", name: "Air", on: true, missing: false, values: [0, 0, 0, 0] }];
    window.renderMixer();
  });
  await page.click("#effect-list .effect-open");
  assert.equal((await sent(page, "openEffect"))[0].id, 7);
  assert.equal(await page.locator(".fx-window").count(), 0);
  assert.deepEqual(page.errors, []);
});

test("sends are fed from a track and opened as their own chain", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  await page.click("#effect-sends .send-add");
  assert.equal((await sent(page, "addSend"))[0].effect, "");
  await page.evaluate(() => {
    project.sends = [{ id: 5, level: 1, inserts: [{ id: 9, type: "gain", on: true, values: [0.5, 0, 0, 0] }] }];
    project.tracks[0].sends = { 5: 0.3 };
    window.renderMixer();
  });
  assert.equal(await page.textContent("#effect-sends output"), "30%");
  await page.click("#effect-sends .send-name");
  assert.equal(await page.textContent("#effects-name"), "センド A");
  await page.click("#effect-list .effect-open");
  assert.match(await page.textContent(".fx-window header span"), /Gain.*センド A/);
  await page.click("#effect-sends .send-remove");
  assert.equal((await sent(page, "removeSend"))[0].id, 5);
  assert.deepEqual(page.errors, []);
});

test("the pane and windows fit every window size without sideways scrolling", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1366, height: 768 }, { width: 1280, height: 720 }, { width: 480, height: 800 }]) {
    const page = await openFx(size);
    await page.locator("#effect-list .effect-open").first().click();
    await page.click("#effect-vst3");
    await page.evaluate(() => receivePlugins({ plugins: [], standard: [], missing: [], instruments: [], scanning: false,
      effects: Array.from({ length: 20 }, (_, i) => ({ path: `p${i}`, classId: "A", name: `A very long effect name number ${i}`, vendor: "Some Maker" })) }));
    const over = await page.evaluate(() => ["effects", "effect-list", "effect-add", "effect-plugins"].map((id) => $(id).scrollWidth - $(id).clientWidth)
      .concat(document.documentElement.scrollWidth - innerWidth));
    assert.deepEqual(over, [0, 0, 0, 0, 0], JSON.stringify(size));
  }
});

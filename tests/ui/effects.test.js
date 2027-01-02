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
    project.tracks[0].inserts = [{ id: 1, type: "gain", name: "Dropa Gain", on: true }, { id: 2, type: "vst3", name: "Air", on: true }];
    openPage("mixer");
    window.renderMixer();
    openEffects(project.tracks[0].id);
  });
  await page.locator("#effects").waitFor();
  return page;
}
const sent = async (page, type) => (await page.evaluate(() => window.sent))
  .filter((m) => m.startsWith(`{"type":"${type}",`)).map((m) => JSON.parse(m));

test("the pane lists names and effects are added, opened, switched, reordered and removed", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  assert.equal(await page.locator("#effect-list .effect").count(), 2);
  await page.click('#effect-add [data-type="gain"]');
  assert.equal((await sent(page, "addEffect"))[0].effect, "gain");
  await page.click("#effect-list .effect:first-child .power");
  const off = (await sent(page, "setEffect")).at(-1);
  assert.deepEqual([off.id, off.on], [1, false]);
  const second = await page.locator("#effect-list .effect:nth-child(2) .effect-open").boundingBox();
  await page.mouse.move(second.x + 10, second.y + 5);
  await page.mouse.down();
  await page.mouse.move(second.x + 10, second.y - 80, { steps: 5 });
  await page.mouse.up();
  assert.deepEqual((await sent(page, "moveEffect")).map((m) => [m.id, m.to]), [[2, 0]]);
  assert.equal((await sent(page, "openEffect")).length, 0, "a drag does not open the screen");
  await page.click("#effect-list .effect:first-child .effect-open");
  assert.equal((await sent(page, "openEffect")).length, 1);
  await page.click("#effect-list .effect:first-child .remove");
  assert.equal((await sent(page, "removeEffect")).length, 1);
  assert.deepEqual(page.errors, []);
});

test("VST3 effects are picked in the pane and open their own screen", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  assert.equal(await page.locator("#effect-plugins").isVisible(), false);
  await page.click("#effect-vst3");
  assert.equal((await sent(page, "scanPlugins")).length, 1);
  await page.locator("#effect-plugins .fx-pick").first().waitFor();
  assert.deepEqual(await page.locator("#effect-plugins .fx-pick > span").allTextContents(), ["Air", "Bright"]);
  await page.click("#effect-plugins .fx-pick >> nth=0");
  const added = (await sent(page, "addEffect"))[0];
  assert.deepEqual([added.effect, added.path, added.classId, added.name], ["vst3", "C:/a.vst3", "A", "Air"]);
  assert.equal(await page.locator("#effect-plugins").isVisible(), false);
  await page.evaluate(() => {
    project.tracks[0].inserts = [{ id: 7, type: "vst3", name: "Air", on: true, missing: false }];
    window.renderMixer();
  });
  await page.click("#effect-list .effect-open");
  assert.equal((await sent(page, "openEffect"))[0].id, 7);
  assert.deepEqual(page.errors, []);
});

test("sends are fed from a track and opened as their own chain", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  await page.click("#effect-sends .send-add");
  assert.equal((await sent(page, "addSend")).length, 1);
  await page.evaluate(() => {
    project.sends = [{ id: 5, level: 1, inserts: [{ id: 9, type: "gain", name: "Dropa Gain", on: true }] }];
    project.tracks[0].sends = { 5: 0.3 };
    window.renderMixer();
  });
  assert.equal(await page.textContent("#effect-sends output"), "30%");
  await page.click("#effect-sends .send-name");
  assert.equal(await page.textContent("#effects-name"), "センド A");
  await page.click("#effect-list .effect-open");
  assert.equal((await sent(page, "openEffect"))[0].id, 9);
  await page.click("#effect-sends .send-remove");
  assert.equal((await sent(page, "removeSend"))[0].id, 5);
  assert.deepEqual(page.errors, []);
});

test("the pane fits every window size without sideways scrolling", async () => {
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

test("VST3 effects are grouped, searched, starred, sorted and the categories are reordered", async () => {
  const page = await openFx({ width: 1280, height: 720 });
  await page.click("#effect-vst3");
  await page.locator("#effect-plugins .fx-pick").first().waitFor();
  await page.evaluate(() => {
    const p = (name, vendor, category) => ({ path: `C:/${name}.vst3`, classId: name, name, vendor, category });
    localStorage.clear();
    pluginScan = { ...pluginScan, scanning: false, effects: [p("Air", "Zed", "Fx|Reverb"), p("Bite", "Acme", "Fx|Dynamics"),
      p("Clamp", "Zed", "Fx|Dynamics"), p("Dust", "Acme", "Fx")] };
    renderEffects();
  });
  const names = () => page.locator("#effect-plugins .fx-pick > span").allTextContents();
  const heads = () => page.locator("#effect-plugins .fx-head > span").allTextContents();
  assert.deepEqual(await heads(), ["Dynamics", "Reverb", "その他"]);
  // Dropa のエフェクトは、分類が違っても一覧では1つにまとめる
  await page.evaluate(() => {
    const own = (name, category) => ({ path: `C:/${name}.vst3`, classId: name, name, vendor: "Konpeitou", category });
    const kept = pluginScan.effects;
    pluginScan = { ...pluginScan, effects: [...kept, own("Dropa EQ", "Fx|EQ"), own("Dropa Limiter", "Fx|Dynamics")] };
    renderEffects();
    window.kept = kept;
  });
  assert.deepEqual(await heads(), ["Dropa", "Dynamics", "Reverb", "その他"]);
  await page.evaluate(() => { pluginScan = { ...pluginScan, effects: window.kept }; renderEffects(); });
  await page.click("#effect-plugins .fx-way");
  assert.deepEqual(await names(), ["Clamp", "Bite", "Air", "Dust"]);
  await page.click("#effect-plugins .fx-way");
  await page.fill("#fx-search", "acme");
  assert.deepEqual(await names(), ["Bite", "Dust"]);
  await page.fill("#fx-search", "");
  await page.click('#effect-plugins .fx-group[data-key="Reverb"] .fx-star');
  assert.deepEqual(await heads(), ["お気に入り", "Dynamics", "その他"]);
  await page.click('#effect-plugins .fx-group[data-key="Dynamics"] .fx-head');
  assert.deepEqual(await names(), ["Air", "Dust"]);
  const other = await page.locator('#effect-plugins .fx-group[data-key=""] .fx-head').boundingBox();
  await page.mouse.move(other.x + 20, other.y + 5);
  await page.mouse.down();
  await page.mouse.move(other.x + 20, other.y - 60, { steps: 6 });
  await page.mouse.up();
  assert.deepEqual(await heads(), ["お気に入り", "その他", "Dynamics"]);
  assert.equal((await sent(page, "addEffect")).length, 0);
  assert.deepEqual(page.errors, []);
});

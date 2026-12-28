const test = require("node:test");
const assert = require("node:assert/strict");
const { start, demoProject } = require("./harness");

const synth = { path: "C:\\VST3\\Synth.vst3", classId: "AA", name: "Vital", vendor: "Maker", category: "synth" };
const last = (page, type) => page.evaluate((type) => window.sent.filter((m) => m[0] === "{").map((m) => JSON.parse(m)).filter((m) => m.type === type).pop(), type);

test("a VST3 instrument can be chosen, shown and opened", async () => {
  const app = await start();
  try {
    const page = await app.open();
    await page.locator(".track .sound-switch button").nth(1).click();
    await page.evaluate((synth) => window.deliver({ type: "plugins", plugins: [], standard: [], missing: [], scanning: false, instruments: [synth] }), synth);
    await page.locator("#sources .leaf", { hasText: "Vital" }).locator(".pick").click();
    assert.deepEqual(await last(page, "setPlugin"), { type: "setPlugin", id: 2, path: synth.path, classId: "AA", name: "Vital" });
    assert.deepEqual(await last(page, "openPlugin"), { type: "openPlugin", id: 2 });  // 選んだら画面も出る

    const project = demoProject();
    project.tracks[1].plugin = { path: synth.path, classId: "AA", name: "Vital", missing: false };
    project.tracks[1].name = "";
    await page.evaluate((project) => window.deliver({ type: "state", project }), project);
    await page.locator("#sources .leaf.picked .open-plugin").click();
    assert.deepEqual(await last(page, "openPlugin"), { type: "openPlugin", id: 2 });
    assert.match(await page.locator(".track .sound-switch button").nth(1).getAttribute("title"), /Vital/);
    await page.evaluate(() => { window.sent.length = 0; });
    await page.locator(".track .sound-open").click();
    assert.deepEqual(await last(page, "openPlugin"), { type: "openPlugin", id: 2 });
    assert.equal(await page.locator(".track .sound-open").count(), 1);

    project.tracks[1].plugin.missing = true;
    await page.evaluate((project) => window.deliver({ type: "state", project }), project);
    await page.locator("#sources .leaf.missing").waitFor();  // state は少し遅れて届く
    assert.equal(await page.locator("#sources .open-plugin").count(), 0);
    assert.deepEqual(page.errors, []);
  } finally {
    await app.stop();
  }
});

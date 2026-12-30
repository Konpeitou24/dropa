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
    await page.locator("#sources .leaf", { hasText: "Vital" }).locator(".pick").dblclick();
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

test("instrument names are shown in full, sorted by kind, with the recent ones on top", async () => {
  const app = await start();
  try {
    const page = await app.open({ width: 1280, height: 720 });
    const list = ["BBC Symphony Orchestra Professional Edition", "MODO BASS 2", "Kontakt 8"].map((name, i) => ({ path: `p${i}`, classId: "AA", name, vendor: "Maker", category: "other" }));
    const button = page.locator(".track .sound-switch button").nth(1);
    await button.click();
    await page.evaluate((instruments) => window.deliver({ type: "plugins", plugins: [], standard: [], missing: [], scanning: false, instruments }), list);
    await page.locator("#sources .leaf", { hasText: "Kontakt" }).waitFor();
    assert.equal(await page.locator('#sources .branch:has([data-category="bass"]) .leaf').innerText(), "MODO BASS 2");
    const cut = await page.evaluate(() => [...document.querySelectorAll("#sources .pick b")].filter((n) => n.scrollWidth > n.clientWidth).length);
    assert.equal(cut, 0);
    await page.locator("#sources .leaf", { hasText: "Kontakt" }).locator(".pick").dblclick();
    await button.click();
    await button.click();
    assert.equal(await page.locator('#sources .branch:has([data-category="often"]) .leaf b').innerText(), "Kontakt 8");
    assert.equal(await page.locator("#sources .leaf", { hasText: "Kontakt" }).count(), 1);
    await page.screenshot({ path: "/tmp/list.png" });
    assert.deepEqual(page.errors, []);
  } finally {
    await app.stop();
  }
});

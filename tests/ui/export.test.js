const { test, before, after } = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness.js");

let app;
before(async () => { app = await start(); });
after(async () => { await app.stop(); });

async function openExport(size) {
  const page = await app.open(size);
  await page.evaluate(() => {
    openPage("export");
    receiveExport({ running: false, progress: 0, error: "", done: "", folder: "C:\\Music\\Dropa" });
  });
  await page.locator("#export").waitFor();
  return page;
}

test("the export page lists the files it will make and sends the choices", async () => {
  const page = await openExport({ width: 1280, height: 720 });
  await page.click('#export [data-option="split"] [data-value="true"]');
  await page.click('#export [data-option="pattern"] [data-value="{no}_{track}"]');
  await page.click('#export [data-value="ogg"]');
  assert.deepEqual(await page.locator("#export-files span").allTextContents(), ["01_Drums", "02_Chords"]);
  assert.match(await page.textContent("#export-path"), /Dropa\\demo\\demo_stems$/);
  await page.click("#export-run");
  const sent = (await page.evaluate(() => window.sent)).filter((m) => m.startsWith('{"type":"export",')).map((m) => JSON.parse(m));
  assert.equal(sent.length, 1);
  assert.deepEqual([sent[0].format, sent[0].split, sent[0].pattern, sent[0].names["1"]], ["ogg", true, "{no}_{track}", "Drums"]);
  assert.deepEqual(page.errors, []);
});

test("while exporting, only cancel is offered and the other screens stay closed", async () => {
  const page = await openExport({ width: 1280, height: 720 });
  await page.evaluate(() => receiveExport({ running: true, progress: 0.42, error: "", done: "", folder: "C:\\Music\\Dropa" }));
  assert.equal(await page.textContent("#export-percent"), "42%");
  assert.equal(await page.locator("#export-run").isVisible(), false);
  await page.evaluate(() => openPage("edit"));
  assert.equal(await page.locator("#export").isVisible(), true);
  await page.click("#export-cancel");
  assert.ok((await page.evaluate(() => window.sent)).includes('{"type":"exportCancel"}'));
  await page.evaluate(() => receiveExport({ running: false, progress: 0, error: "", done: "C:\\Music\\Dropa\\demo\\demo.wav", folder: "C:\\Music\\Dropa" }));
  assert.match(await page.textContent("#export-result-text"), /demo\.wav$/);
  assert.deepEqual(page.errors, []);
});

test("the export page fits every window size without stray scrolling", async () => {
  for (const [width, height] of [[1920, 1080], [1366, 768], [1280, 720], [480, 800]]) {
    const page = await openExport({ width, height });
    await page.waitForTimeout(400);
    const over = await page.evaluate(() => [...document.querySelectorAll("html, header, #export, #export article, #export [data-option]")]
      .filter((n) => n.scrollWidth > n.clientWidth || n.scrollHeight > n.clientHeight && n.id !== "export")
      .map((n) => n.id || n.tagName));
    assert.deepEqual(over, [], `${width}x${height}`);
  }
});

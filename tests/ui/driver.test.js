const test = require("node:test");
const assert = require("node:assert");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

const count = (page, type) => page.evaluate((t) => window.sent.filter((m) => m.includes(`"${t}"`)).length, type);

async function openDriver() {
  const page = await app.open();
  await page.evaluate(() => showDriver(true));
  return page;
}

test("opening another driver tab only looks; choosing a device switches", async () => {
  const page = await openDriver();
  const before = await count(page, "audioSettings");
  await page.locator('#driver-modes [data-mode="exclusive"]').click();
  assert.equal(await count(page, "audioSettings"), before);
  assert.equal(await count(page, "audioDevices"), 1);
  await page.evaluate(() => receiveDevices({ mode: "exclusive", outputs: [{ id: "a", name: "A" }], inputs: [] }));
  assert.ok(await page.locator('#driver-modes [data-mode="shared"].in-use').count());
  await page.locator("#driver-outputs button").click();
  assert.equal(await count(page, "audioSettings"), before + 1);
  assert.ok(await page.locator('#driver-modes [data-mode="exclusive"].in-use').count());
  assert.deepEqual(page.errors, []);
});

test("coming back to the window reopens the driver only after its panel was opened", async () => {
  const page = await openDriver();
  await page.evaluate(() => receiveAudio({ mode: "shared", ok: true, device: "", rate: 48000, frames: 480, latency: 10, inputLatency: 0, rates: [], sizes: [], outputs: [], inputs: [] }));
  const focus = () => page.evaluate(() => window.dispatchEvent(new Event("focus")));
  const before = await count(page, "audioSettings");
  await focus();
  assert.equal(await count(page, "audioSettings"), before);
  await page.locator("#driver-panel").click();
  await focus();
  await focus();
  assert.equal(await count(page, "audioSettings"), before + 1);
});

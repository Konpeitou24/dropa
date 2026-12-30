"use strict";
// 録音: ボタンと R、オーディオトラックの行、録っている途中の箱
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

const tell = async (page, data) => { await page.evaluate((d) => window.deliver(d), data); await page.waitForTimeout(80); };
const sent = (page) => page.evaluate(() => window.sent.join("\n"));

for (const [width, height] of [[1920, 1080], [1366, 768], [1280, 720], [480, 800]]) {
  test(`recording ${width}x${height}`, async () => {
    const page = await app.open({ width, height });
    await page.evaluate(() => { window.sent.length = 0; });
    await page.keyboard.press("r");
    assert.match(await sent(page), /"toggleRecord","id":\d+,"count":4/);
    // 数えの間は、上の数字が 1 から進む
    const dots = (count) => page.evaluate((c) => { renderTransport({ ...transport, playing: c > 0, count: c }); return [document.getElementById("count-in").hidden, document.querySelector("#count-in b.on")?.dataset.n ?? ""]; }, count);
    assert.deepEqual(await dots(3), [false, "2"]);
    const bounds = await page.locator("#count-in").boundingBox();
    const island = await page.locator("#island #play").boundingBox();
    assert.ok(bounds.x >= 0 && bounds.x + bounds.width <= width && Math.abs(bounds.height - island.height) <= 3 && bounds.y >= island.y + island.height, JSON.stringify([bounds, island]));
    await page.waitForTimeout(300);
    await page.screenshot({ path: `/tmp/i39/count-${width}.png` });
    // 1マスは正方形
    const cells = await page.locator("#count-in > *").evaluateAll((nodes) => nodes.map((n) => [n.getBoundingClientRect().width, n.parentNode.clientHeight]));
    assert.ok(cells.slice(1).every(([w, h]) => Math.abs(w - h) <= 1), JSON.stringify(cells));
    // 設定で線と札を選ぶと、操作盤の下に付く
    for (const style of ["lines", "tab", "box"]) {
      await page.evaluate((s) => document.querySelector(`[data-count-name="${s}"]`).click(), style);
      await dots(3);
      await page.waitForTimeout(300);
      await page.screenshot({ path: `/tmp/i39/count-${style}-${width}.png` });
      const at = await page.locator("#count-in").boundingBox(), base = await page.locator("#island").boundingBox();
      assert.ok(at.x >= 0 && at.x + at.width <= width, `${style} ${JSON.stringify(at)}`);
      if (style !== "box") assert.ok(Math.abs(at.x + at.width / 2 - base.x - base.width / 2) <= 1 && Math.abs(at.y - base.y - base.height) <= 2, `${style} ${JSON.stringify([at, base])}`);
    }
    assert.deepEqual(await dots(0), [true, ""]);
    await page.locator("#record").click();

    await page.evaluate(() => {
      project.tracks.push({ id: 3, name: "", number: 1, audio: true, clips: [[0, 8]], notes: [], volume: 1, pan: 0, mute: false, solo: false, column: -1, row: -1 });
      project.tracks.push({ id: 4, name: "", number: 2, audio: true, clips: [], notes: [], volume: 1, pan: 0, mute: false, solo: false, column: -1, row: -1 });
      renderState({ ...project });
    });
    await tell(page, { type: "waves", tracks: [{ id: 3, bars: 2, set: [0, 1].map((bar) => [bar, Array.from({ length: 64 }, (_, i) => (i * 37) % 200)]) }] });
    await tell(page, { type: "recording", on: true, track: 4, start: 4, seconds: 3, peaks: Array.from({ length: 60 }, (_, i) => (i * 53) % 230) });
    const rows = page.locator(".track.audio");
    assert.equal(await rows.count(), 2);
    await rows.nth(0).locator(".sound-switch button[data-sound]").click();
    assert.equal(await page.locator("#sources .sampler-card.picked b").textContent(), "録音");
    await page.locator("#sources-close").click();
    await page.evaluate(() => { window.sent.length = 0; });
    await page.locator(".track").nth(1).locator(".sound-switch button[data-sound]").click();
    await page.locator('#sources-tabs [data-mode="sampler"]').click();
    const card = page.locator("#sources .card-pick", { hasText: "録音" });
    await card.click();
    assert.doesNotMatch(await sent(page), /"setAudioTrack"/);  // 1回では切り替えない
    await card.dblclick();
    assert.match(await sent(page), /"setAudioTrack","id":2/);
    await page.locator("#sources-close").click();
    assert.equal(await rows.nth(1).locator(".taking").count(), 1);
    assert.equal(await page.locator("#record").getAttribute("aria-pressed"), "true");

    // 録音は箱を出さない。フォーカスした範囲を、キーと右ボタンで編集する
    assert.equal(await page.locator(".clip").count(), 0);
    await rows.nth(0).locator(".lane").click({ position: { x: 20, y: 5 } });
    await page.waitForTimeout(400);
    await page.evaluate(() => { window.sent.length = 0; });
    await page.keyboard.press("Delete");
    assert.match(await sent(page), /"editClips","op":"erase","id":3,"from":0,"to":4/);
    await page.evaluate(() => { window.sent.length = 0; });
    await page.keyboard.press("Control+d");
    assert.match(await sent(page), /"op":"duplicate","id":3,"from":0,"to":4/);
    assert.deepEqual(await page.evaluate(() => [focus.from, focus.to]), [4, 8]);
    await page.evaluate(() => { window.sent.length = 0; });
    await rows.nth(0).locator(".lane").click({ button: "right", position: { x: 20, y: 5 } });
    await page.screenshot({ path: `/tmp/i39/clip-${width}.png` });
    await page.getByRole("menuitem", { name: "切り取り" }).click();
    assert.match(await sent(page), /"op":"copy"[\s\S]*"op":"erase"/);

    // 録音のトラックを押すと、鍵盤ではなく音程の欄が出る
    await rows.nth(0).locator(".lane").click({ position: { x: 20, y: 5 } });
    await page.waitForTimeout(400);
    assert.ok(await page.locator("#tune").isVisible() && (await page.locator("#grid").isHidden()));

    const over = await page.evaluate(() => [document.documentElement.scrollWidth - innerWidth, document.documentElement.scrollHeight - innerHeight]);
    assert.deepEqual(over.map((v) => Math.max(0, v)), [0, 0]);
    const head = await rows.nth(0).locator(".track-head").evaluate((node) => [node.scrollWidth - node.clientWidth, node.scrollHeight - node.clientHeight]);
    assert.ok(head[0] <= 0 && head[1] <= 0, `head overflows ${head}`);
    await page.screenshot({ path: `/tmp/i39/rec-${width}.png` });

    await tell(page, { type: "recording", on: false, track: 0, start: -1, seconds: 0, peaks: [] });
    assert.equal(await page.locator(".taking").count(), 0);
    await tell(page, { type: "recording", on: true, midi: true, track: 2, start: 4, now: 12, notes: [[60, 4, 2], [67, 7, 1]] });
    assert.equal(await page.locator('.track[data-id="2"] .taking').count(), 1);
    await page.screenshot({ path: `/tmp/i39/midi-${width}.png` });
    await tell(page, { type: "recording", on: false, track: 0 });
    assert.equal(await page.locator(".taking").count(), 0);
    assert.deepEqual(page.errors, []);
    await page.close();
  });
}
